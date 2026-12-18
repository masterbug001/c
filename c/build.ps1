# Build Square Race (MinGW gcc + SDL3)
$SDL = "SDL3-3.4.22/x86_64-w64-mingw32"
$Output = "output"

# Create the output folder if needed
New-Item -ItemType Directory -Force -Path $Output | Out-Null

# Compile every .c file in this folder
$Sources = Get-ChildItem -Path . -Filter *.c | ForEach-Object { $_.Name }
gcc $Sources -o "$Output/main.exe" `
    -O2 -Wall -Wextra `
    -I "$SDL/include" `
    -L "$SDL/lib" `
    -lSDL3 -lm

if ($LASTEXITCODE -ne 0) {
    Write-Host "Build failed!" -ForegroundColor Red
    exit 1
}

# Copy the SDL DLL next to the exe
Copy-Item "$SDL/bin/SDL3.dll" "$Output/" -Force

Write-Host "Build done! Run output/main.exe" -ForegroundColor Green
