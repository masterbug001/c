# Caminhos
$SDL = "SDL3-3.4.22/x86_64-w64-mingw32"
$Output = "output"

# Criar pasta output caso não exista
New-Item -ItemType Directory -Force -Path $Output | Out-Null

# Compilar
gcc main.c -o "$Output/main.exe" `
    -O2 -Wall -Wextra `
    -I "$SDL/include" `
    -L "$SDL/lib" `
    -lSDL3

# Verificar se compilou corretamente
if ($LASTEXITCODE -ne 0) {
    Write-Host "Erro na compilacao!" -ForegroundColor Red
    exit 1
}

# Copiar DLL
Copy-Item "$SDL/bin/SDL3.dll" "$Output/"

# Copiar as fases
New-Item -ItemType Directory -Force -Path "$Output/levels" | Out-Null
Copy-Item "levels/*.txt" "$Output/levels/" -Force

Write-Host "Compilacao concluida!" -ForegroundColor Green
