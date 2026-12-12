$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = Join-Path $root ('build\transaction-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($work) | Out-Null
$assembly = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes("$root\dist\NCMThemeFollowerInstaller.exe"))
$type = $assembly.GetType('NCMThemeFollowerInstaller.Deployment', $true)
$flags = [Reflection.BindingFlags]'NonPublic,Instance,Static'
$constructor = $type.GetConstructor($flags,$null,[type[]]@([string],[string],[string]),$null)
$target = $constructor.Invoke([object[]]@([string]$work,"$work\machine.ini","$work\user.ini"))
function Invoke-Deployment([string]$method,[object[]]$parameters = @()) {
    $type.GetMethod($method,$flags).Invoke($target,$parameters)
}
function Require([bool]$condition,[string]$reason) { if (!$condition) { throw $reason } }
function Expect-Failure([scriptblock]$operation,[string]$message) {
    try { & $operation } catch { if ($_.Exception.ToString().Contains($message)) { return }; throw }
    throw 'Operation unexpectedly succeeded'
}
$install = [Action]{Invoke-Deployment 'Install' @([Action]{[IO.File]::WriteAllText("$work\user.ini",'new')})}
[IO.File]::WriteAllText("$work\user.ini",'old')
[IO.File]::WriteAllText("$work\WINMM.dll",'foreign')
Expect-Failure {Invoke-Deployment Change @($install)} '无法确认来源'
Require ([IO.File]::ReadAllText("$work\WINMM.dll") -eq 'foreign') 'foreign file modified'
[IO.File]::Move("$work\WINMM.dll", "$work\foreign.keep")
$failed = [Action]{Invoke-Deployment 'Install' @([Action]{[IO.File]::WriteAllText("$work\user.ini",'failed'); throw 'cancel-test'})}
Expect-Failure {Invoke-Deployment Change @($failed)} '已恢复变更前'
Require (([IO.File]::ReadAllText("$work\user.ini") -eq 'old') -and !(Test-Path "$work\winmm_orig.dll")) 'failed transaction left changes'
$first = Invoke-Deployment Change @($install)
Require ((Get-FileHash "$work\WINMM.dll").Hash -eq (Get-FileHash "$root\dist\WINMM.dll").Hash) 'payload mismatch'
[IO.File]::WriteAllText("$work\user.ini",'before upgrade')
$unchanged = [datetime]::UtcNow.AddDays(-1)
[IO.File]::SetLastWriteTimeUtc("$work\WINMM.dll",$unchanged)
$second = Invoke-Deployment Change @($install)
Require ([IO.File]::GetLastWriteTimeUtc("$work\WINMM.dll") -eq $unchanged) 'identical payload replaced'
$updated = [IO.File]::ReadAllText("$work\user.ini")
Require ($updated -eq 'new') 'configuration skipped on reinstall'
$third = Invoke-Deployment Rollback
Require ([IO.File]::ReadAllText("$work\user.ini") -eq 'before upgrade') 'settings rollback failed'
$removed = Invoke-Deployment Change @([Action]{Invoke-Deployment Uninstall})
Require (!(Test-Path "$work\WINMM.dll") -and (Test-Path $first) -and (Test-Path "$work\user.ini")) 'uninstall failed'
$recovered = Invoke-Deployment Rollback
Require ((Get-FileHash "$work\WINMM.dll").Hash -eq (Get-FileHash "$root\dist\WINMM.dll").Hash) 'uninstall recovery failed'
[IO.File]::WriteAllText("$work\user.ini",'healthy')
$healthy = Invoke-Deployment Change @($install)
[IO.File]::WriteAllText("$work\user.ini",'broken')
$broken = Invoke-Deployment Change @($install)
[IO.File]::WriteAllText("$broken\do-not-restore",'failed smoke test')
$safeRestore = Invoke-Deployment Rollback
Require (([IO.File]::ReadAllText("$work\user.ini") -eq 'healthy') -and (Test-Path "$broken\complete")) 'failed version selected or deleted'
$now = [datetime]::Now
$processes = [Collections.Generic.Dictionary[int,datetime]]::new()
$processes.Add(12,$now.AddMinutes(-3))
$line = $now.ToString('yyyy-MM-dd HH:mm:ss') + ' [INFO] page pid=12 browser=7 epoch=4 '
function Status([string[]]$events) { Invoke-Deployment PageStatus @($events,$processes,$now,$true) }
Require ((Status @(($line+'autorun'))) -match '等待主页面') 'autorun without app reported ready'
Require ((Status @(($line+'autorun'),($line+'mounting'))) -match '加载插件') 'mounting state'
Require ((Status @(($line+'autorun'),($line+'ready'))) -match '等待 AMLL') 'running before requested AMLL ready'
Require ((Status @(($line+'autorun'),($line+'amll-ready'),($line+'timeout'))) -notmatch '运行正常') 'timed out page'
Require ((Status @(($line+'amll-ready'))) -match '运行正常') 'active page not recognized'
Require ((Status @(($line+'amll-ready'),($line+'closed'))) -notmatch '运行正常') 'closed page'
Require ((Status @(($line.Replace('epoch=4','epoch=5')+'waiting'),($line+'amll-ready'))) -notmatch '运行正常') 'late ack after navigation'
Require ((Status @(($line+'closed'),($line+'amll-ready'))) -notmatch '运行正常') 'late ack after close'
Require ((Status @(($line.Replace('pid=12','pid=17')+'amll-ready'))) -notmatch '运行正常') 'wrong PID'
Require ((Status @(($line.Replace($line.Substring(0,19),$now.AddSeconds(-99).ToString('yyyy-MM-dd HH:mm:ss'))+'amll-ready'))) -notmatch '运行正常') 'expired page'
Require ((Status @(($line+'amll-error'))) -match '失败') 'unhealthy AMLL'
Require ((Status @(($line+'waiting-cef'))) -match '等待客户端加载 CEF') 'slow CEF start'
Require ((Status @(($line+'waiting-cef'),($line+'cef-loaded'))) -notmatch '等待客户端加载 CEF|运行正常') 'late CEF load'
Require ((Status @(($line+'amll-ready'),($line+'timeout'))) -match '正在重试') 'timeout after ready'
Write-Output 'PASS installer ownership, failure rollback, upgrade, uninstall, recovery, page health'
