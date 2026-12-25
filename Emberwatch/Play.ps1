Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

try {
    $engine = $env:ENGINE
    $project = $env:PROJECT
    if ([string]::IsNullOrWhiteSpace($engine) -or -not (Test-Path -LiteralPath $engine -PathType Leaf)) {
        [Console]::Error.WriteLine('Missing or invalid ENGINE executable.')
        exit 1
    }
    if ([string]::IsNullOrWhiteSpace($project) -or -not (Test-Path -LiteralPath $project -PathType Leaf)) {
        [Console]::Error.WriteLine('Missing or invalid PROJECT uproject file.')
        exit 1
    }

    $childEnv = @{}
    foreach ($entry in [Environment]::GetEnvironmentVariables().GetEnumerator()) {
        $childEnv[[string]$entry.Key] = [string]$entry.Value
    }

    $offline = $args -contains '-NoAINPCLLM'
    if ($offline) {
        $childEnv.Remove('DEEPSEEK_API_KEY')
    } elseif ([string]::IsNullOrWhiteSpace($env:DEEPSEEK_API_KEY)) {
        $desktop = [Environment]::GetFolderPath('Desktop')
        $candidates = @()
        if (-not [string]::IsNullOrWhiteSpace($desktop) -and (Test-Path -LiteralPath $desktop -PathType Container)) {
            foreach ($item in (Get-ChildItem -LiteralPath $desktop -File -Filter '*.txt' -ErrorAction SilentlyContinue)) {
                $base = [System.IO.Path]::GetFileNameWithoutExtension($item.Name)
                if ([regex]::IsMatch($base, '^sk-[A-Za-z0-9_-]{20,}$')) {
                    $candidates += $base
                }
            }
        }
        if ($candidates.Count -eq 1) {
            $selectedKey = [string]$candidates[0]
            $childEnv['DEEPSEEK_API_KEY'] = $selectedKey
            $childEnv['AINPC_LLM_URL'] = 'https://api.deepseek.com/chat/completions'
        }
        else {
            [Console]::Error.WriteLine('Warning: no DeepSeek API key was auto-loaded and none is present in the environment.')
        }
    }

    $quotedArgs = @()
    foreach ($a in $args) {
        $s = [string]$a
        if ($s -match '^[A-Za-z0-9_./:\\=-]+$') {
            $quotedArgs += $s
        }
        else {
            $escaped = $s -replace '(\\*)"', '$1$1\"'
            $escaped = [regex]::Replace($escaped, '(\\+)$', '$1$1')
            $quotedArgs += '"' + $escaped + '"'
        }
    }

    $gameArgs = @(
        ('"' + $project + '"'),
        '/Game/ThirdPerson/Lvl_ThirdPerson',
        '-game',
        '-Emberwatch',
        '-windowed',
        '-ResX=1280',
        '-ResY=720'
    ) + $quotedArgs
    $argumentString = ($gameArgs -join ' ')

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $engine
    $psi.Arguments = $argumentString
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $false
    $psi.EnvironmentVariables.Clear()
    foreach ($key in $childEnv.Keys) {
        $psi.EnvironmentVariables[$key] = [string]$childEnv[$key]
    }
    $proc = [System.Diagnostics.Process]::Start($psi)
    if ($null -eq $proc) {
        [Console]::Error.WriteLine('Failed to start engine process.')
        exit 1
    }
    $proc.WaitForExit()
    exit $proc.ExitCode
}
catch {
    [Console]::Error.WriteLine('Could not start the game. Check UE_ROOT and the local project.')
    exit 1
}