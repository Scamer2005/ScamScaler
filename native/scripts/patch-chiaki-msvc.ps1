<#
.SYNOPSIS
    Patches upstream chiaki-ng (libchiaki) C99 VLAs so it compiles cleanly under MSVC (cl.exe).
.DESCRIPTION
    Idempotent patcher covering all 5 source files in third_party\chiaki-ng\lib\src\ that
    use C99 Variable-Length Arrays (unsupported by MSVC C compiler):
      - session.c        (init_response)
      - ctrl.c           (buf[buf_size] -> buf[256], init_response)
      - regist.c         (init_response)
      - remote\rudp.c    (init/session/ack/switch fixed sizes; cookie/subdata/ctrl/recv heap)
      - remote\holepunch.c (msg_buf, candidates arrays, fixed_json)
#>
[CmdletBinding()]
param(
    [string]$ChiakiDir = ""
)

$ErrorActionPreference = "Stop"
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

if (-not $ChiakiDir) {
    $ChiakiDir = Join-Path $PSScriptRoot "..\third_party\chiaki-ng"
}
if (-not (Test-Path (Join-Path $ChiakiDir "lib\src"))) {
    Write-Host "[SKIP] chiaki-ng not found at $ChiakiDir" -ForegroundColor DarkGray
    exit 0
}
$ChiakiDir = (Resolve-Path $ChiakiDir).Path

function Load-CFile([string]$rel) {
    $p = Join-Path $ChiakiDir $rel
    if (-not (Test-Path $p)) {
        throw "Expected chiaki-ng file missing: $p"
    }
    $t = [System.IO.File]::ReadAllText($p, $utf8NoBom)
    $nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }
    return @{ Path = $p; Text = $t; NL = $nl; Changed = $false }
}

function Save-CFile($f) {
    if ($f.Changed) {
        [System.IO.File]::WriteAllText($f.Path, $f.Text, $utf8NoBom)
        Write-Host "[PATCHED] $($f.Path)" -ForegroundColor Green
    }
}

function Replace-Once([string]$text, [string]$pattern, [scriptblock]$build, [string]$label) {
    $rx = [regex]$pattern
    $hits = $rx.Matches($text)
    if ($hits.Count -ne 1) {
        throw "[$label] Expected exactly 1 match, found $($hits.Count)."
    }
    $rep = & $build $hits[0]
    Write-Host "  OK: $label" -ForegroundColor DarkGreen
    return $rx.Replace($text, [System.Text.RegularExpressions.MatchEvaluator]{ param($x) $rep }, 1)
}

function Patch-InitResponseVla($f, [string]$label) {
    if ($f.Text -match 'uint8_t \*init_response = malloc\(') {
        return
    }
    $pat = '(?m)^([ \t]*)size_t init_response_size = message\.data_size - 8;\r?\n[ \t]*uint8_t init_response\[init_response_size\];\r?\n[ \t]*memcpy\(init_response, message\.data \+ 8, init_response_size\);\r?\n[ \t]*chiaki_rudp_message_pointers_free\(&message\);\r?\n[ \t]*(err = chiaki_rudp_send_recv\([^;]+;)'
    $f.Text = Replace-Once $f.Text $pat {
        param($m)
        $i = $m.Groups[1].Value
        $sendCall = $m.Groups[2].Value
        $before = $f.Text.Substring([Math]::Max(0, $m.Index - 300), [Math]::Min(300, $m.Index))
        $exitStmt = if ($before -match '(goto\s+\w+\s*;|return\s+[^;]+;)(?![\s\S]*(?:goto\s+\w+\s*;|return\s+[^;]+;))' -and $Matches[1].StartsWith('goto')) {
            "err = CHIAKI_ERR_MEMORY; $($Matches[1])"
        } else {
            "return CHIAKI_ERR_MEMORY;"
        }
        @(
            "${i}size_t init_response_size = message.data_size - 8;"
            "${i}uint8_t *init_response = malloc(init_response_size ? init_response_size : 1);"
            "${i}if(!init_response)"
            "${i}{"
            "${i}`tchiaki_rudp_message_pointers_free(&message);"
            "${i}`t$exitStmt"
            "${i}}"
            "${i}if(init_response_size)"
            "${i}`tmemcpy(init_response, message.data + 8, init_response_size);"
            "${i}chiaki_rudp_message_pointers_free(&message);"
            "${i}${sendCall}"
            "${i}free(init_response);"
        ) -join $f.NL
    } $label
    $f.Changed = $true
}

Write-Host "Checking chiaki-ng MSVC compatibility patches..." -ForegroundColor Cyan

# 1) session.c
$session = Load-CFile "lib\src\session.c"
Patch-InitResponseVla $session "session.c init_response"
Save-CFile $session

# 2) ctrl.c
$ctrl = Load-CFile "lib\src\ctrl.c"
Patch-InitResponseVla $ctrl "ctrl.c init_response"
if ($ctrl.Text -notmatch 'uint8_t buf\[256\];') {
    $ctrl.Text = Replace-Once $ctrl.Text '(?m)^([ \t]*)uint8_t buf\[buf_size\];' {
        param($m) "$($m.Groups[1].Value)uint8_t buf[256];"
    } "ctrl.c buf[256]"
    $ctrl.Changed = $true
}
Save-CFile $ctrl

# 3) regist.c
$reg = Load-CFile "lib\src\regist.c"
Patch-InitResponseVla $reg "regist.c init_response"
Save-CFile $reg

# 4) remote\rudp.c
$rudp = Load-CFile "lib\src\remote\rudp.c"
if ($rudp.Text -notmatch 'Error allocating memory for rudp recv buffer') {
    $nl = $rudp.NL
    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)message\.data_size = 14;\r?\n([ \t]*)uint8_t data\[message\.data_size\];' {
        param($m) "$($m.Groups[1].Value)message.data_size = 14;${nl}$($m.Groups[2].Value)uint8_t data[14];"
    } "rudp.c init data[14]"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)uint8_t data\[message\.data_size\];\r?\n([ \t]*const uint8_t after_header)' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}uint8_t *data = malloc(message.data_size);"
            "${i}if(!data)"
            "${i}{"
            "${i}`tfree(serialized_msg);"
            "${i}`tCHIAKI_LOGE(rudp->log, `"Error allocating memory for rudp message data`");"
            "${i}`treturn CHIAKI_ERR_MEMORY;"
            "${i}}"
            $m.Groups[2].Value
        ) -join $nl
    } "rudp.c cookie data malloc"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)memcpy\(data \+ 14, response_buf, response_size\);\r?\n[ \t]*message\.data = data;\r?\n[ \t]*rudp_message_serialize\(&message, serialized_msg, &msg_size\);' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}memcpy(data + 14, response_buf, response_size);"
            "${i}message.data = data;"
            "${i}rudp_message_serialize(&message, serialized_msg, &msg_size);"
            "${i}free(data);"
        ) -join $nl
    } "rudp.c cookie data free"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)uint8_t subdata\[subMessage\.data_size\];' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}uint8_t *subdata = malloc(subMessage.data_size);"
            "${i}if(!subdata)"
            "${i}{"
            "${i}`tCHIAKI_LOGE(rudp->log, `"Error allocating memory for rudp submessage data`");"
            "${i}`treturn CHIAKI_ERR_MEMORY;"
            "${i}}"
        ) -join $nl
    } "rudp.c session subdata malloc"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)if\(!serialized_msg\)\r?\n[ \t]*\{\r?\n[ \t]*CHIAKI_LOGE\(rudp->log, "Error allocating memory for rudp message"\);\r?\n[ \t]*return CHIAKI_ERR_MEMORY;\r?\n[ \t]*\}\r?\n[ \t]*size_t msg_size = 0;\r?\n[ \t]*message\.size = \(0xC << 12\) \| \(8 \+ message\.data_size\);\r?\n[ \t]*uint8_t data\[message\.data_size\];' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}if(!serialized_msg)"
            "${i}{"
            "${i}`tfree(subdata);"
            "${i}`tCHIAKI_LOGE(rudp->log, `"Error allocating memory for rudp message`");"
            "${i}`treturn CHIAKI_ERR_MEMORY;"
            "${i}}"
            "${i}size_t msg_size = 0;"
            "${i}message.size = (0xC << 12) | (8 + message.data_size);"
            "${i}uint8_t data[4];"
        ) -join $nl
    } "rudp.c session data[4] + subdata err free"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)\*\(chiaki_unaligned_uint16_t \*\)\(data \+ 2\) = htons\(remote_counter\);\r?\n[ \t]*message\.data = data;\r?\n[ \t]*rudp_message_serialize\(&message, serialized_msg, &msg_size\);' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}*(chiaki_unaligned_uint16_t *)(data + 2) = htons(remote_counter);"
            "${i}message.data = data;"
            "${i}rudp_message_serialize(&message, serialized_msg, &msg_size);"
            "${i}free(subdata);"
        ) -join $nl
    } "rudp.c session subdata free"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)uint8_t data\[message\.data_size\];\r?\n([ \t]*const uint8_t after_counters)' {
        param($m) "$($m.Groups[1].Value)uint8_t data[6];${nl}$($m.Groups[2].Value)"
    } "rudp.c ack data[6]"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)uint8_t data\[message\.data_size\];\r?\n([ \t]*\*\(chiaki_unaligned_uint16_t \*\)\(data\) = htons\(counter\);\r?\n[ \t]*memcpy\(data \+ 2, ctrl_message, ctrl_message_size\);)' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}uint8_t *data = malloc(message.data_size);"
            "${i}if(!data)"
            "${i}{"
            "${i}`tfree(serialized_msg);"
            "${i}`tCHIAKI_LOGE(rudp->log, `"Error allocating memory for rudp message data`");"
            "${i}`treturn CHIAKI_ERR_MEMORY;"
            "${i}}"
            $m.Groups[2].Value
        ) -join $nl
    } "rudp.c ctrl data malloc"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)memcpy\(data \+ 2, ctrl_message, ctrl_message_size\);\r?\n[ \t]*message\.data = data;\r?\n[ \t]*rudp_message_serialize\(&message, serialized_msg, &msg_size\);' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}memcpy(data + 2, ctrl_message, ctrl_message_size);"
            "${i}message.data = data;"
            "${i}rudp_message_serialize(&message, serialized_msg, &msg_size);"
            "${i}free(data);"
        ) -join $nl
    } "rudp.c ctrl data free"

    $rudp.Text = Replace-Once $rudp.Text '(?m)^([ \t]*)uint8_t data\[message\.data_size\];\r?\n([ \t]*const size_t buf_size = 16;\r?\n)[ \t]*uint8_t buf\[buf_size\];' {
        param($m)
        $i = $m.Groups[1].Value
        "${i}uint8_t data[26];${nl}$($m.Groups[2].Value)${i}uint8_t buf[16];"
    } "rudp.c switch data[26] + buf[16]"

    $rudp.Text = Replace-Once $rudp.Text '(?s)CHIAKI_EXPORT ChiakiErrorCode chiaki_rudp_select_recv\(RudpInstance \*rudp, size_t buf_size,\s+RudpMessage \*message\)\r?\n\{.*?\r?\n\}' {
        param($m)
        @(
            'CHIAKI_EXPORT ChiakiErrorCode chiaki_rudp_select_recv(RudpInstance *rudp, size_t buf_size, RudpMessage *message)'
            '{'
            '	uint8_t *buf = malloc(buf_size ? buf_size : 1);'
            '	if(!buf)'
            '	{'
            '		CHIAKI_LOGE(rudp->log, "Error allocating memory for rudp recv buffer");'
            '		return CHIAKI_ERR_MEMORY;'
            '	}'
            '	ChiakiErrorCode err = chiaki_stop_pipe_select_single(&rudp->stop_pipe, rudp->sock, false, RUDP_EXPECT_TIMEOUT_MS);'
            '	if(err == CHIAKI_ERR_TIMEOUT || err == CHIAKI_ERR_CANCELED)'
            '	{'
            '		free(buf);'
            '		return err;'
            '	}'
            '	if(err != CHIAKI_ERR_SUCCESS)'
            '	{'
            '		CHIAKI_LOGE(rudp->log, "Rudp select failed: " CHIAKI_SOCKET_ERROR_FMT, CHIAKI_SOCKET_ERROR_VALUE);'
            '		free(buf);'
            '		return err;'
            '	}'
            '	CHIAKI_SSIZET_TYPE received_sz = recv(rudp->sock, (CHIAKI_SOCKET_BUF_TYPE) buf, buf_size, 0);'
            '	if(received_sz <= 8)'
            '	{'
            '		if(received_sz < 0)'
            '			CHIAKI_LOGE(rudp->log, "Rudp recv failed: " CHIAKI_SOCKET_ERROR_FMT, CHIAKI_SOCKET_ERROR_VALUE);'
            '		else'
            '			CHIAKI_LOGE(rudp->log, "Rudp recv returned less than the required 8 byte RUDP header");'
            '		free(buf);'
            '		return CHIAKI_ERR_NETWORK;'
            '	}'
            '	CHIAKI_LOGV(rudp->log, "Receiving message:");'
            '	chiaki_log_hexdump(rudp->log, CHIAKI_LOG_VERBOSE, buf, received_sz);'
            '	err = chiaki_rudp_message_parse(buf, received_sz, message);'
            '	free(buf);'
            '	return err;'
            '}'
        ) -join $nl
    } "rudp.c select_recv"

    $rudp.Text = Replace-Once $rudp.Text '(?s)CHIAKI_EXPORT ChiakiErrorCode chiaki_rudp_recv_only\(RudpInstance \*rudp, size_t buf_size,\s+RudpMessage \*message\)\r?\n\{.*?\r?\n\}' {
        param($m)
        @(
            'CHIAKI_EXPORT ChiakiErrorCode chiaki_rudp_recv_only(RudpInstance *rudp, size_t buf_size, RudpMessage *message)'
            '{'
            '	uint8_t *buf = malloc(buf_size ? buf_size : 1);'
            '	if(!buf)'
            '	{'
            '		CHIAKI_LOGE(rudp->log, "Error allocating memory for rudp recv buffer");'
            '		return CHIAKI_ERR_MEMORY;'
            '	}'
            '	CHIAKI_SSIZET_TYPE received_sz = recv(rudp->sock, (CHIAKI_SOCKET_BUF_TYPE) buf, buf_size, 0);'
            '	if(received_sz <= 8)'
            '	{'
            '		if(received_sz < 0)'
            '			CHIAKI_LOGE(rudp->log, "Rudp recv failed: " CHIAKI_SOCKET_ERROR_FMT, CHIAKI_SOCKET_ERROR_VALUE);'
            '		else'
            '			CHIAKI_LOGE(rudp->log, "Rudp recv returned less than the required 8 byte RUDP header");'
            '		free(buf);'
            '		return CHIAKI_ERR_NETWORK;'
            '	}'
            '	CHIAKI_LOGV(rudp->log, "Receiving message:");'
            '	chiaki_log_hexdump(rudp->log, CHIAKI_LOG_VERBOSE, buf, received_sz);'
            '	ChiakiErrorCode err = chiaki_rudp_message_parse(buf, received_sz, message);'
            '	free(buf);'
            '	return err;'
            '}'
        ) -join $nl
    } "rudp.c recv_only"

    $rudp.Changed = $true
}
Save-CFile $rudp

# 5) remote\holepunch.c
$hp = Load-CFile "lib\src\remote\holepunch.c"
if ($hp.Text -notmatch 'char \*msg_buf = malloc\(') {
    $nl = $hp.NL
    $hp.Text = Replace-Once $hp.Text '(?ms)^([ \t]*)char msg_buf\[sizeof\(session_message_envelope_fmt\) \* 2 \+ payload_len\];\r?\n[ \t]*snprintf\(\r?\n[ \t]*msg_buf, sizeof\(msg_buf\), session_message_envelope_fmt,(.*?\r?\n[ \t]*if\(!curl\)\r?\n[ \t]*\{\r?\n[ \t]*free\(payload_str\);\r?\n[ \t]*free\(response_data\.data\);)' {
        param($m)
        $i = $m.Groups[1].Value
        $rest = $m.Groups[2].Value
        @(
            "${i}size_t msg_buf_size = sizeof(session_message_envelope_fmt) * 2 + payload_len;"
            "${i}char *msg_buf = malloc(msg_buf_size);"
            "${i}if(!msg_buf)"
            "${i}{"
            "${i}`tfree(payload_str);"
            "${i}`tfree(response_data.data);"
            "${i}`tCHIAKI_LOGE(session->log, `"Error allocating memory for holepunch message buffer`");"
            "${i}`treturn CHIAKI_ERR_MEMORY;"
            "${i}}"
            "${i}snprintf("
            "${i}`tmsg_buf, msg_buf_size, session_message_envelope_fmt,$rest"
            "${i}`tfree(msg_buf);"
        ) -join $nl
    } "holepunch.c msg_buf malloc + !curl free"

    $hp.Text = Replace-Once $hp.Text '(?ms)(http_send_session_message: Sending holepunch session message failed with CURL error.*?cleanup:\r?\n[ \t]*curl_easy_cleanup\(curl\);\r?\n[ \t]*free\(payload_str\);\r?\n)([ \t]*free\(response_data\.data\);)' {
        param($m)
        "$($m.Groups[1].Value)$($m.Groups[2].Value)${nl}`tfree(msg_buf);"
    } "holepunch.c msg_buf cleanup free"

    $hp.Text = Replace-Once $hp.Text '(?m)^([ \t]*)struct sockaddr_storage addrs\[num_candidates \+ EXTRA_CANDIDATE_ADDRESSES\];\r?\n[ \t]*socklen_t lens\[num_candidates \+ EXTRA_CANDIDATE_ADDRESSES\];\r?\n[ \t]*Candidate candidates\[num_candidates \+ EXTRA_CANDIDATE_ADDRESSES\];\r?\n[ \t]*memcpy\(candidates, candidates_received, num_candidates \* sizeof\(Candidate\)\);\r?\n[ \t]*int responses_received\[num_candidates \+ EXTRA_CANDIDATE_ADDRESSES\];' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}size_t total_candidates = num_candidates + EXTRA_CANDIDATE_ADDRESSES;"
            "${i}struct sockaddr_storage *addrs = calloc(total_candidates ? total_candidates : 1, sizeof(*addrs));"
            "${i}socklen_t *lens = calloc(total_candidates ? total_candidates : 1, sizeof(*lens));"
            "${i}Candidate *candidates = calloc(total_candidates ? total_candidates : 1, sizeof(*candidates));"
            "${i}int *responses_received = calloc(total_candidates ? total_candidates : 1, sizeof(*responses_received));"
            "${i}if(!addrs || !lens || !candidates || !responses_received)"
            "${i}{"
            "${i}`terr = CHIAKI_ERR_MEMORY;"
            "${i}`tgoto cleanup_sockets;"
            "${i}}"
            "${i}memcpy(candidates, candidates_received, num_candidates * sizeof(Candidate));"
        ) -join $nl
    } "holepunch.c candidates calloc"

    $hp.Text = Replace-Once $hp.Text '(?m)^([ \t]*)return CHIAKI_ERR_SUCCESS;\r?\n[ \t]*\r?\ncleanup_sockets:' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}free(addrs);"
            "${i}free(lens);"
            "${i}free(candidates);"
            "${i}free(responses_received);"
            "${i}return CHIAKI_ERR_SUCCESS;"
            ""
            "cleanup_sockets:"
            "${i}free(addrs);"
            "${i}free(lens);"
            "${i}free(candidates);"
            "${i}free(responses_received);"
        ) -join $nl
    } "holepunch.c candidates free"

    $hp.Text = Replace-Once $hp.Text '(?ms)^([ \t]*)char fixed_json\[strlen\(json\) \+ 3\];[^\r\n]*\r?\n[ \t]*memset\(fixed_json, 0, sizeof\(fixed_json\)\);\r?\n([ \t]*strncpy\(fixed_json, json, prefix_len\);.*?JSON_C_TO_STRING_PRETTY\)\);\r?\n[ \t]*\})' {
        param($m)
        $i = $m.Groups[1].Value
        @(
            "${i}size_t fixed_json_size = strlen(json) + 3; // {} + \0"
            "${i}char *fixed_json = calloc(fixed_json_size, 1);"
            "${i}if(!fixed_json)"
            "${i}{"
            "${i}`tCHIAKI_LOGE(log, `"Could not allocate fixed json buffer`");"
            "${i}`treturn NULL;"
            "${i}}"
            $m.Groups[2].Value
            "${i}free(fixed_json);"
        ) -join $nl
    } "holepunch.c fixed_json calloc + free"

    $hp.Changed = $true
}
Save-CFile $hp

Write-Host "[OK] chiaki-ng MSVC compatibility patches verified." -ForegroundColor Green
