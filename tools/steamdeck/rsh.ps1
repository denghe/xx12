param([Parameter(Mandatory = $true)][string]$RemoteCommand)
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
$env:SSH_ASKPASS = Join-Path $dir 'askpass.cmd'
$env:SSH_ASKPASS_REQUIRE = 'force'
$env:DISPLAY = 'localhost:0'
& ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o PreferredAuthentications=password -o PubkeyAuthentication=no -o NumberOfPasswordPrompts=1 -o ConnectTimeout=10 deck@10.0.0.206 $RemoteCommand
exit $LASTEXITCODE