[CmdletBinding()]
param([string]$Port = 'COM4')

$ErrorActionPreference = 'Stop'
$culture = [Globalization.CultureInfo]::InvariantCulture
$format = 'yyyy-MM-dd HH:mm:ss'
$serial = [IO.Ports.SerialPort]::new($Port, 115200)
$serial.ReadTimeout = 300
$serial.WriteTimeout = 1000
$serial.NewLine = "`r`n"

function Read-RtcTimestamp {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.ElapsedMilliseconds -lt 2000) {
        try {
            $record = $serial.ReadLine().Trim()
        } catch [System.TimeoutException] {
            continue
        }
        if ($record -match '^D,\d+,INFO,rtc,(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})$') {
            return [DateTime]::ParseExact($Matches[1], $format, $culture)
        }
    }
}

try {
    $serial.Open()
    for ($attempt = 0; $attempt -lt 3; $attempt++) {
        $serial.DiscardInBuffer()
        $serial.WriteLine('')
        $serial.WriteLine('TIME ' + [DateTime]::Now.ToString($format, $culture))
        $written = Read-RtcTimestamp
        if ($null -eq $written) { continue }

        Start-Sleep -Milliseconds 1250
        $serial.WriteLine('TIME?')
        $confirmed = Read-RtcTimestamp
        if ($null -ne $confirmed -and $confirmed -gt $written -and
            [Math]::Abs(($confirmed - [DateTime]::Now).TotalSeconds) -le 3) {
            Write-Output "RTC verified on $Port at $($confirmed.ToString($format, $culture)) (host local time)."
            return
        }
    }
    throw "No verified RTC update on $Port. Check the console RX connection and installed firmware."
} finally {
    $serial.Dispose()
}
