@echo off
chcp 65001 >nul
set "SSP_PLAY_SELF=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$t = [IO.File]::ReadAllText($env:SSP_PLAY_SELF, [Text.Encoding]::UTF8); iex (($t -split '\n#ps1\r?\n', 2)[1])" && exit /b 0 || exit /b 1
#ps1
# 슈퍼 시프 파티 실행기. 두 번 누르면 WSL, 리눅스 프로그램, 게임 받기, 빌드를 차례로 확인하고 게임을 띄운다.
# 걸음마다 이미 돼 있으면 바로 넘어가서 두 번째부터는 몇 초면 뜬다.
# 맨 위의 cmd 네 줄은 #ps1 줄 아래(윈도우에 들어 있는 파워셸 5.1)를 읽어 돌리기만 한다. 이 파일 하나만 받아도 되게
# 하려는 것이다. exit 를 같은 줄에 두어 cmd 는 이 아래를 읽지 않는다.
# 이 파일은 CRLF 로 둔다(.gitattributes 에서 바꾸지 않게 했다). LF 이면 cmd 가 줄을 엉뚱한 자리에서 읽어 이 아래의
# 조각을 명령으로 돌린다.
# SSP_PLAY_DRYRUN=1 이면 시험으로 돈다: 관리자 창, 프로필 쓰기, 게임 창 띄우기는 하지 않고 무엇을 할지만 적는다.
$dry = "$env:SSP_PLAY_DRYRUN".Trim() -eq '1'   # cmd 에서 set X=1 && ... 로 주면 값 끝에 빈칸이 붙는다
$env:WSL_UTF8 = '1'                            # wsl.exe 가 자기 말을 UTF-16 이 아니라 UTF-8 로 내게 한다
$repo = 'https://github.com/2026SuperSyp/2026_sysprog.git'

# 안 되면 까닭을 적고 키를 누를 때까지 창을 둔다(두 번 눌러 연 창은 끝나면 바로 닫혀서 읽을 수 없다).
# 입력이 닫혀 있으면(시험할 때 < NUL) ReadKey 가 실패하므로 기다리지 않고 끝낸다.
function Stop-Play($why, $out) {
    if ($out) { $out | Select-Object -Last 40 | Out-Host }
    Write-Host $why -ForegroundColor Yellow
    Write-Host '아무 키나 누르면 닫힙니다.'
    try { [void][Console]::ReadKey($true) } catch {}
    exit 1
}
trap { Stop-Play "뜻밖의 문제가 생겼습니다: $_" }

Write-Host '[1/5] WSL 확인 ...'
# 기본 배포판에게 자기 이름을 말하게 한다. WSL 이나 배포판이 없거나 뜨지 못하면 이름이 나오지 않는다.
# (wsl -l -q 는 UTF-16 으로 나오고 어느 것이 기본 배포판인지 알려 주지 않는다.)
$d = try { "$(wsl.exe -e sh -c 'echo $WSL_DISTRO_NAME')".Trim() } catch {}
if ($LASTEXITCODE -or $d -notmatch '^[\w.-]+$') {
    Write-Host '      WSL(윈도우 안의 리눅스)을 설치합니다. 관리자 창에서 "예"를 누르고, 사용자 이름과 비밀번호를 물으면 정한 뒤 그 창을 닫아 주세요.'
    $inst = 'wsl.exe --install -d Ubuntu-24.04'
    if ($dry) { Write-Host "      (시험) 관리자로 띄울 명령: $inst" }
    # 설치 창이 끝나자마자 닫히면 '다시 시작하세요' 같은 말을 읽을 수 없어서 pause 를 붙인다.
    else { try { Start-Process cmd.exe "/c $inst & pause" -Verb RunAs -Wait -ErrorAction Stop } catch { Stop-Play '관리자 허락을 받지 못해 설치하지 못했습니다.' } }
    Stop-Play '윈도우가 다시 시작하라고 했으면 다시 시작하고, 우분투 사용자를 다 만든 뒤 play.cmd 를 다시 두 번 눌러 주세요.'
}

Write-Host '[2/5] 리눅스 프로그램 확인 (gcc, make, git, bluez) ...'
# gcc, make 는 빌드에, git 은 게임 받기에, bluez 는 에어팟 연결에 쓴다. root 로 돌려 비밀번호를 묻지 않는다.
$pkg = 'gcc make git bluez'
wsl.exe -d $d -u root -e sh -c "dpkg -s $pkg >/dev/null 2>&1"
if ($LASTEXITCODE) {
    Write-Host '      없는 것을 설치합니다(몇 분 걸릴 수 있습니다) ...'
    # 처음 켠 우분투는 자동 업데이트가 설치 잠금을 쥐고 있을 때가 있어서 5분까지 기다린다.
    $out = wsl.exe -d $d -u root -e sh -c "exec 2>&1; apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y -o DPkg::Lock::Timeout=300 $pkg"
    if ($LASTEXITCODE) { Stop-Play '리눅스 프로그램을 설치하지 못했습니다. 인터넷 연결을 확인하고 다시 실행해 주세요.' $out }
}

Write-Host '[3/5] 게임 받기 ...'
$git = 'exec 2>&1; export GIT_TERMINAL_PROMPT=0;'   # git 이 아이디를 묻느라 멈추지 않게 한다
wsl.exe -d $d --cd ~ -e test -d 2026_sysprog/.git
if ($LASTEXITCODE) {
    $out = wsl.exe -d $d --cd ~ -e sh -c "$git git clone -q $repo 2026_sysprog"
    if ($LASTEXITCODE) { Stop-Play '게임을 받지 못했습니다. 인터넷 연결을 확인하고 다시 실행해 주세요.' $out }
} else {
    # 받을 수 없으면(인터넷이 없음, 고친 파일과 겹침, 갈라짐) 지금 있는 것으로 한다. --ff-only 는 그때 아무것도 바꾸지 않는다.
    # 인터넷이 멈춘 듯 느리면 60초에서 끊는다.
    $null = wsl.exe -d $d --cd ~ -e sh -c "$git timeout 60 git -C 2026_sysprog pull -q --ff-only"
    if ($LASTEXITCODE) { Write-Host '      새 버전을 받지 못했습니다(지금 있는 것으로 실행)' }
}

Write-Host '[4/5] 빌드 (처음에는 조금 걸립니다) ...'
# -s 는 명령 줄을 찍지 않아서 실패했을 때 오류만 남는다. -j 는 처음 빌드를 CPU 수만큼 나눠 빨리 끝낸다.
$out = wsl.exe -d $d --cd ~ -e sh -c 'exec 2>&1; make -s -j$(nproc) -C 2026_sysprog release'
if ($LASTEXITCODE) { Stop-Play '빌드하지 못했습니다. 위의 내용을 게임을 만든 사람에게 보여 주세요.' $out }

Write-Host '[5/5] 게임 시작 ...'
$game = "-d $d --cd ~/2026_sysprog -e build/release/client"
if (Get-Command wt.exe -ErrorAction SilentlyContinue) {
    # 그림을 픽셀 그대로 받게 맞춘 프로필(tools/wt_profile.json)을 Windows Terminal 의 조각 설정으로 넣는다. 바뀔 때만 쓴다.
    # 파일 이름은 docs/guide.md 에서 손으로 넣으라고 한 것과 같게 해서 같은 프로필이 두 번 생기지 않게 한다.
    # 방금 처음 넣었으면 이미 켜져 있는 Windows Terminal 은 아직 이 프로필을 모를 수 있다. 그러면 기본 프로필로 뜨는데,
    # 게임이 창 크기를 보고 그림의 배율을 고르므로 그대로 할 수 있다. 터미널을 새로 켜면 그다음부터 이 프로필로 뜬다.
    $f = "$env:LOCALAPPDATA\Microsoft\Windows Terminal\Fragments\SuperSypParty\profile.json"
    $j = (wsl.exe -d $d --cd ~ -e cat 2026_sysprog/tools/wt_profile.json) -join "`n"
    $new = -not (Test-Path $f) -or [IO.File]::ReadAllText($f) -cne $j
    if ($dry) { Write-Host "      (시험) 프로필 $f : $(if ($new) { '새로 씀' } else { '바뀐 것 없음' })" }
    elseif ($new) { [void][IO.Directory]::CreateDirectory((Split-Path $f)); [IO.File]::WriteAllText($f, $j) }
    $exe = 'wt.exe'; $arg = "-F -p `"Super Syp Party HD`" wsl.exe $game"
} else { $exe = 'wsl.exe'; $arg = $game }
if ($dry) { Write-Host "      (시험) 띄울 명령: $exe $arg"; exit 0 }
if ($exe -eq 'wt.exe') { Start-Process wt.exe $arg; exit 0 }
# Windows Terminal 이 없으면 이 창에서 돌린다. 게임이 잘못 끝나면 까닭을 읽을 수 있게 창을 둔다.
$p = Start-Process wsl.exe $arg -NoNewWindow -Wait -PassThru
if ($p.ExitCode) { Stop-Play "게임이 잘못 끝났습니다(코드 $($p.ExitCode))." }
