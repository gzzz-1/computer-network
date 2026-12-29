# Exercise the two packaged Qt windows through Windows accessibility, with no SDK on PATH.
param([Parameter(Mandatory)][string]$Folder, [switch]$ListControls)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$dir=(Resolve-Path -LiteralPath $Folder).Path
$exe=Join-Path $dir 'BUPT-Talk.exe'
if (!(Test-Path -LiteralPath $exe)) { throw 'Missing packaged executable' }
$original=$env:Path
$oldPlugin=$env:QT_PLUGIN_PATH
$oldQt=$env:QT_QPA_PLATFORM_PLUGIN_PATH
$instances=@()
function Get-TalkElements($app) {
    $app.Refresh()
    if ($app.HasExited) { throw "BUPT Talk exited early ($($app.ExitCode))" }
    if ($app.MainWindowHandle -eq [IntPtr]::Zero) { return }
    $window=[System.Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
    if ($null -eq $window) { return }
    $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
}
function Wait-TalkControl($app, [string]$id, [int]$seconds=12) {
    $end=(Get-Date).AddSeconds($seconds)
    do {
        try {
            foreach($element in (Get-TalkElements $app)) {
                if (($element.Current.AutomationId -split '\.')[-1] -eq $id -and $element.Current.IsEnabled -and !$element.Current.IsOffscreen) {
                    return $element
                }
            }
        } catch [System.Windows.Automation.ElementNotAvailableException] {}
        Start-Sleep -Milliseconds 200
    } while ((Get-Date) -lt $end)
    throw "Timed out on $($app.Id) control $id"
}
function Invoke-TalkControl($app,[string]$id) {
    $element=Wait-TalkControl $app $id
    $action=$element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
    $action.Invoke()
    Write-Output "OK $($app.Id) $id"
    Start-Sleep -Milliseconds 250
}
try {
    $demos=Get-CimInstance Win32_Process -Filter "Name='BUPT-Talk.exe'" |
        Where-Object { $_.CommandLine -match '--demo-[ab]\b' }
    if ($demos) { throw 'Close both self-test windows before the package test.' }
    $env:Path="$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_PLUGIN_PATH=''
    $env:QT_QPA_PLATFORM_PLUGIN_PATH=''
    foreach($arg in '--demo-a','--demo-b') {
        # These are the interactive application windows under test. UIA needs visible controls.
        $instances+=Start-Process -FilePath $exe -WorkingDirectory $dir -ArgumentList $arg -PassThru
    }
    $a,$b=$instances
    Start-Sleep -Seconds 2
    if ($ListControls) {
        Start-Sleep -Seconds 3
        foreach ($item in (Get-TalkElements $b)) {
            if (!$item.Current.IsOffscreen) {
                Write-Output "$($item.Current.AutomationId) :: $($item.Current.Name) :: $($item.Current.ClassName)"
            }
        }
    } else {
        $null=Wait-TalkControl $b 'dialVideo'
        Invoke-TalkControl $a 'dialVoice'
        Invoke-TalkControl $b 'accept'
        Invoke-TalkControl $a 'mute'
        Invoke-TalkControl $a 'mute'
        Invoke-TalkControl $b 'end'
        $null=Wait-TalkControl $a 'dialVoice'
        Invoke-TalkControl $b 'dialVideo'
        Invoke-TalkControl $a 'accept'
        $null=Wait-TalkControl $a 'toggleVideo'
        Start-Sleep -Seconds 3
        Invoke-TalkControl $b 'toggleVideo'
        Invoke-TalkControl $b 'toggleVideo'
        Invoke-TalkControl $a 'liveQuality'
        $null=Wait-TalkControl $a 'exportStats'
        Invoke-TalkControl $a 'backToCall'
        Invoke-TalkControl $a 'end'
        $null=Wait-TalkControl $a 'dialVoice'
        $null=Wait-TalkControl $b 'dialVoice'
        Invoke-TalkControl $a 'tab2'
        $null=Wait-TalkControl $a 'clearCalls'
        Invoke-TalkControl $b 'tab3'
        $null=Wait-TalkControl $b 'exportSignals'
        Write-Output 'PASS voice, video, media control, statistics, history and SIP views'
    }
} catch {
    Write-Warning $_.Exception.Message
    throw
} finally {
    foreach ($instance in $instances) {
        $instance.Refresh()
        for ($attempt=0;$attempt -lt 20 -and !$instance.HasExited;$attempt++) {
            $instance.Refresh()
            if ($instance.CloseMainWindow()) { break }
            Start-Sleep -Milliseconds 250
        }
    }
    foreach ($instance in $instances) {
        if (!$instance.WaitForExit(10000)) { throw "Client $($instance.Id) failed to exit" }
        if ($instance.ExitCode -ne 0) { throw "Exit code $($instance.ExitCode)" }
    }
    $env:Path=$original
    $env:QT_PLUGIN_PATH=$oldPlugin
    $env:QT_QPA_PLATFORM_PLUGIN_PATH=$oldQt
}
