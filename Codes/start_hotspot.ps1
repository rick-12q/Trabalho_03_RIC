$ErrorActionPreference = "Stop"

$CodesDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ConfigFile = Join-Path $CodesDir "hotspot_config.h"

if (-not (Test-Path $ConfigFile)) {
    Write-Host "Arquivo hotspot_config.h nao encontrado." -ForegroundColor Red
    Write-Host "Copie hotspot_config.example.h para hotspot_config.h e configure SSID/senha."
    exit 2
}

$configText = Get-Content $ConfigFile -Raw
$ssidMatch = [regex]::Match($configText, '#define\s+HOTSPOT_SSID\s+"([^"]+)"')
$passMatch = [regex]::Match($configText, '#define\s+HOTSPOT_PASSWORD\s+"([^"]+)"')

if (-not $ssidMatch.Success -or -not $passMatch.Success) {
    Write-Host "HOTSPOT_SSID/HOTSPOT_PASSWORD nao encontrados em hotspot_config.h." -ForegroundColor Red
    exit 2
}
$Ssid = $ssidMatch.Groups[1].Value
$Password = $passMatch.Groups[1].Value

if ($Ssid.Length -lt 1 -or $Ssid.Length -gt 32) {
    Write-Host "SSID deve ter entre 1 e 32 caracteres." -ForegroundColor Red
    exit 2
}
if ($Password.Length -lt 8 -or $Password.Length -gt 63) {
    Write-Host "A senha do hotspot WPA2 deve ter entre 8 e 63 caracteres." -ForegroundColor Red
    exit 2
}

try {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime

    $null = [Windows.Networking.Connectivity.NetworkInformation, Windows, ContentType=WindowsRuntime]
    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows, ContentType=WindowsRuntime]
    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringAccessPointConfiguration, Windows, ContentType=WindowsRuntime]

    function Wait-WinRT($Operation) {
        $operationType = $Operation.GetType()
        $resultType = $operationType.GenericTypeArguments[0]
        $method = [System.WindowsRuntimeSystemExtensions].GetMethods() |
            Where-Object {
                $_.Name -eq "AsTask" -and $_.IsGenericMethod -and
                $_.GetParameters().Count -eq 1 -and
                $_.GetParameters()[0].ParameterType.Name -like "IAsyncOperation*"
            } | Select-Object -First 1
        if (-not $method) { throw "Nao foi possivel localizar a ponte WinRT AsTask." }
        $task = $method.MakeGenericMethod($resultType).Invoke($null, @($Operation))
        $task.GetAwaiter().GetResult()
    }

    $profile = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
    if (-not $profile) {
        throw "O Windows nao encontrou um perfil de Internet ativo. Conecte o notebook a uma rede primeiro."
    }

    $managerType = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]
    $manager = $managerType::CreateFromConnectionProfile($profile)
    $accessPoint = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringAccessPointConfiguration]::new()
    $accessPoint.Ssid = $Ssid
    $accessPoint.Passphrase = $Password

    $configureResult = Wait-WinRT ($manager.ConfigureAccessPointAsync($accessPoint))
    if ($configureResult.Status.ToString() -ne "Success") {
        throw "Falha ao configurar o hotspot: $($configureResult.Status)"
    }

    $state = $manager.TetheringOperationalState.ToString()
    if ($state -ne "On") {
        $startResult = Wait-WinRT ($manager.StartTetheringAsync())
        if ($startResult.Status.ToString() -notin @("Success", "AlreadyOn")) {
            throw "O Windows nao iniciou o hotspot: $($startResult.Status)"
        }
    }

    Write-Host ""
    Write-Host "Hotspot do Windows iniciado/configurado." -ForegroundColor Green
    Write-Host "SSID: $Ssid"
    Write-Host "Senha: (oculta)"
    Write-Host "O ESP32 recebera seu IP por DHCP."
    Write-Host "O firmware usa o gateway DHCP como IP do backend neste notebook."
}
catch {
    Write-Host ""
    Write-Host "Nao foi possivel iniciar/configurar o Hotspot movel automaticamente." -ForegroundColor Red
    Write-Host $_.Exception.Message
    Write-Host "Verifique se o adaptador Wi-Fi suporta Mobile Hotspot e se o Windows permite compartilhamento."
    Write-Host "Como alternativa, ative Configuracoes > Rede e Internet > Hotspot movel."
    exit 1
}
