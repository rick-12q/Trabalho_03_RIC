
$ErrorActionPreference = "Stop"

$CodesDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ConfigFile = Join-Path $CodesDir "hotspot_config.h"

# ============================================================
# 1. Ler configuracao
# ============================================================

Write-Host ""
Write-Host "==========================================" -ForegroundColor Cyan
Write-Host " ESP32 VOICE PANEL - WINDOWS HOTSPOT" -ForegroundColor Cyan
Write-Host "==========================================" -ForegroundColor Cyan

if (-not (Test-Path $ConfigFile)) {
    Write-Host "Arquivo hotspot_config.h nao encontrado." -ForegroundColor Red
    exit 2
}

$configText = Get-Content $ConfigFile -Raw

$ssidMatch = [regex]::Match(
    $configText,
    '#define\s+HOTSPOT_SSID\s+"([^"]+)"'
)

$passMatch = [regex]::Match(
    $configText,
    '#define\s+HOTSPOT_PASSWORD\s+"([^"]+)"'
)

if (-not $ssidMatch.Success -or -not $passMatch.Success) {
    Write-Host "SSID ou senha nao encontrados em hotspot_config.h." -ForegroundColor Red
    exit 2
}

$Ssid = $ssidMatch.Groups[1].Value
$Password = $passMatch.Groups[1].Value

if ($Ssid.Length -lt 1 -or $Ssid.Length -gt 32) {
    throw "SSID deve possuir entre 1 e 32 caracteres."
}

if ($Password.Length -lt 8 -or $Password.Length -gt 63) {
    throw "A senha deve possuir entre 8 e 63 caracteres."
}

Write-Host "SSID: $Ssid"
Write-Host "Senha: validada (oculta)"

# ============================================================
# 2. Carregar APIs WinRT
# ============================================================

try {

    Write-Host ""
    Write-Host "Carregando APIs do Windows..." -ForegroundColor Cyan

    Add-Type -AssemblyName System.Runtime.WindowsRuntime

    $null = [Windows.Networking.Connectivity.NetworkInformation, Windows, ContentType=WindowsRuntime]

    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows, ContentType=WindowsRuntime]

    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringAccessPointConfiguration, Windows, ContentType=WindowsRuntime]

    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult, Windows, ContentType=WindowsRuntime]

    # ========================================================
    # 3. Localizar metodos AsTask
    # ========================================================

    Write-Host "Identificando metodos assincronos do Windows..." -ForegroundColor Cyan

    $bindingFlags = [System.Reflection.BindingFlags]::Public -bor `
                    [System.Reflection.BindingFlags]::Static

    $extensionsType = [System.WindowsRuntimeSystemExtensions]

    $asTaskMethods = $extensionsType.GetMethods($bindingFlags)

    if ($null -eq $asTaskMethods) {
        throw "Nao foi possivel acessar os metodos do Windows Runtime."
    }

    # IAsyncAction -> Task
    $actionMethod = $asTaskMethods | Where-Object {

        $parameters = $_.GetParameters()

        $_.Name -eq "AsTask" -and
        -not $_.IsGenericMethod -and
        $parameters.Count -eq 1

    } | Select-Object -First 1

    if ($null -eq $actionMethod) {
        throw "Metodo AsTask para IAsyncAction nao encontrado."
    }

    # IAsyncOperation<T> -> Task<T>
    # Busca menos restritiva para compatibilidade com WinRT.

    $operationMethod = $asTaskMethods | Where-Object {

        $parameters = $_.GetParameters()

        $_.Name -eq "AsTask" -and
        $_.IsGenericMethodDefinition -and
        $_.GetGenericArguments().Count -eq 1 -and
        $parameters.Count -eq 1

    } | Select-Object -First 1

    if ($null -eq $operationMethod) {
        throw "Metodo AsTask generico para IAsyncOperation<T> nao encontrado."
    }

    Write-Host "Metodos assincronos identificados." -ForegroundColor Green

    # ========================================================
    # 4. Funcoes auxiliares
    # ========================================================

    function Wait-WinRTAction {

        param(
            [Parameter(Mandatory = $true)]
            [object]$Operation
        )

        if ($null -eq $Operation) {
            throw "A operacao IAsyncAction retornou nulo."
        }

        $task = $actionMethod.Invoke(
            $null,
            [object[]]@($Operation)
        )

        if ($null -eq $task) {
            throw "Nao foi possivel converter IAsyncAction em Task."
        }

        $task.GetAwaiter().GetResult()
    }

    function Wait-WinRTOperation {

        param(
            [Parameter(Mandatory = $true)]
            [object]$Operation,

            [Parameter(Mandatory = $true)]
            [Type]$ResultType
        )

        if ($null -eq $Operation) {
            throw "A operacao IAsyncOperation retornou nulo."
        }

        $closedMethod = $operationMethod.MakeGenericMethod(
            [Type[]]@($ResultType)
        )

        $task = $closedMethod.Invoke(
            $null,
            [object[]]@($Operation)
        )

        if ($null -eq $task) {
            throw "Nao foi possivel converter IAsyncOperation em Task."
        }

        return $task.GetAwaiter().GetResult()
    }

    # ========================================================
    # 5. Obter perfil de Internet
    # ========================================================

    Write-Host ""
    Write-Host "Verificando conexao de Internet..." -ForegroundColor Cyan

    $profile = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()

    if ($null -eq $profile) {
        throw "Nenhum perfil de Internet ativo foi encontrado."
    }

    Write-Host "Perfil de Internet encontrado." -ForegroundColor Green

    # ========================================================
    # 6. Verificar capacidade do hotspot
    # ========================================================

    $capability = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::GetTetheringCapabilityFromConnectionProfile($profile)

    Write-Host "Capacidade do hotspot: $capability"

    if ([string]$capability -ne "Enabled") {
        throw "O Windows informou que o tethering nao esta habilitado: $capability"
    }

    # ========================================================
    # 7. Criar gerenciador
    # ========================================================

    Write-Host ""
    Write-Host "Criando gerenciador do hotspot..." -ForegroundColor Cyan

    $manager = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($profile)

    if ($null -eq $manager) {
        throw "O gerenciador do hotspot retornou nulo."
    }

    $state = [string]$manager.TetheringOperationalState

    Write-Host "Estado atual: $state"

    # ========================================================
    # 8. Configurar ponto de acesso
    # ========================================================

    if ($state -ne "On") {

        Write-Host ""
        Write-Host "Configurando SSID e senha..." -ForegroundColor Cyan

        $accessPoint = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringAccessPointConfiguration]::new()

        $accessPoint.Ssid = $Ssid
        $accessPoint.Passphrase = $Password

        $configureOperation = $manager.ConfigureAccessPointAsync($accessPoint)

        Wait-WinRTAction -Operation $configureOperation

        Write-Host "Configuracao aplicada com sucesso." -ForegroundColor Green

        # ====================================================
        # 9. Iniciar hotspot
        # ====================================================

        Write-Host ""
        Write-Host "Iniciando Mobile Hotspot..." -ForegroundColor Cyan

        $startOperation = $manager.StartTetheringAsync()

        $resultType = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult]

        $startResult = Wait-WinRTOperation `
            -Operation $startOperation `
            -ResultType $resultType

        if ($null -eq $startResult) {
            throw "O Windows retornou resultado nulo ao iniciar o hotspot."
        }

        $startStatus = [string]$startResult.Status

        Write-Host "Resultado da inicializacao: $startStatus"

        if ($startStatus -ne "Success") {

            $additionalMessage = $startResult.AdditionalErrorMessage

            throw "Falha ao iniciar hotspot: $startStatus. $additionalMessage"
        }

    }
    else {

        Write-Host ""
        Write-Host "Hotspot ja esta ativo." -ForegroundColor Green

        Write-Host "O script nao alterara as credenciais de uma sessao ativa."
    }

    # ========================================================
    # 10. Confirmar inicializacao
    # ========================================================

    Start-Sleep -Seconds 2

    $finalState = [string]$manager.TetheringOperationalState

    if ($finalState -ne "On") {
        throw "O hotspot nao confirmou o estado On. Estado atual: $finalState"
    }

    Write-Host ""
    Write-Host "==========================================" -ForegroundColor Green
    Write-Host " HOTSPOT INICIADO COM SUCESSO" -ForegroundColor Green
    Write-Host "==========================================" -ForegroundColor Green
    Write-Host ""
    Write-Host "SSID: $Ssid"
    Write-Host "Senha: (oculta)"
    Write-Host "Estado: $finalState"
    Write-Host ""
    Write-Host "O ESP32 podera conectar ao notebook."
    Write-Host "O backend sera acessivel pela porta 8000."
    Write-Host ""

    exit 0

}
catch {

    $errorMessage = $_.Exception.Message

    if ($_.Exception.InnerException) {
        $errorMessage = $_.Exception.InnerException.Message
    }

    Write-Host ""
    Write-Host "==========================================" -ForegroundColor Red
    Write-Host " ERRO NA INICIALIZACAO DO HOTSPOT" -ForegroundColor Red
    Write-Host "==========================================" -ForegroundColor Red
    Write-Host ""
    Write-Host "Detalhes: $errorMessage" -ForegroundColor Yellow
    Write-Host ""

    exit 1
}
