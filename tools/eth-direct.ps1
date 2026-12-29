<#
  网线直连兜底（Windows 侧）

  把有线网卡（以太网 3 / Realtek PCIe GbE）临时设成 192.168.50.2/24，无默认网关：
    - 只有 192.168.50.0/24 走网线；
    - 上网仍走 WLAN，不受影响；
    - 插网线直连树莓派后：ssh mzy@192.168.50.1

  用法：双击 eth-direct-on.cmd 开启；双击 eth-direct-off.cmd 恢复 DHCP。
  需要管理员权限，脚本会自己弹 UAC 确认。
#>
param(
    [ValidateSet('on', 'off')]
    [string]$Mode = 'on'
)

$ErrorActionPreference = 'Stop'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argLine = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Mode $Mode"
    Start-Process -FilePath 'powershell.exe' -ArgumentList $argLine -Verb RunAs
    exit
}

try {
    $nic = Get-NetAdapter -Physical -ErrorAction SilentlyContinue |
        Where-Object { $_.InterfaceDescription -match 'Realtek PCIe GbE' } |
        Select-Object -First 1
    if (-not $nic) {
        $nic = Get-NetAdapter -Name '以太网 3' -ErrorAction SilentlyContinue |
            Select-Object -First 1
    }
    if (-not $nic) {
        Write-Host '找不到有线网卡（Realtek PCIe GbE / 以太网 3）。'
        exit 1
    }

    $idx = $nic.ifIndex
    $ip = '192.168.50.2'
    $tip = '192.168.50.1'

    # 先关 DHCP，清掉旧 IPv4 地址（包括 169.254 的自动地址）
    Set-NetIPInterface -InterfaceIndex $idx -AddressFamily IPv4 -Dhcp Disabled
    Get-NetIPAddress -InterfaceIndex $idx -AddressFamily IPv4 -ErrorAction SilentlyContinue |
        Remove-NetIPAddress -Confirm:$false -ErrorAction SilentlyContinue

    if ($Mode -eq 'on') {
        # 不设 DefaultGateway：互联网仍走 WiFi，只有 192.168.50.0/24 走网线
        New-NetIPAddress -InterfaceIndex $idx -AddressFamily IPv4 -IPAddress $ip -PrefixLength 24 | Out-Null
        Write-Host "[OK] $($nic.Name) 已设为 $ip/24（无网关）"
        Write-Host "现在插网线直连树莓派，然后： ssh mzy@$tip"
    }
    else {
        Set-NetIPInterface -InterfaceIndex $idx -AddressFamily IPv4 -Dhcp Enabled
        Write-Host "[OK] $($nic.Name) 已恢复自动获取（DHCP）"
    }

    Get-NetIPAddress -InterfaceIndex $idx -AddressFamily IPv4 -ErrorAction SilentlyContinue |
        Format-Table InterfaceAlias, IPAddress, PrefixLength, PrefixOrigin, AddressState -AutoSize
}
catch {
    Write-Host "[错误] $($_.Exception.Message)"
    Read-Host '按回车关闭'
    exit 1
}
finally {
    Write-Host '按回车关闭...'
    Read-Host | Out-Null
}
