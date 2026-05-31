param(
    [Parameter(Mandatory = $true)]
    [string]$Input,

    [string]$VideoOut = "video.mjpg",
    [string]$AudioOut = "example.mp3",
    [ValidateSet("tbv", "mjpg")]
    [string]$Format = "mjpg",
    [int]$Width = 128,
    [int]$Height = 32,
    [int]$Fps = 50,
    [int]$JpegQuality = 5,
    [switch]$NoAudio
)

$ErrorActionPreference = "Stop"

function Require-Command($Name) {
    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) {
        throw "$Name not found in PATH"
    }
}

function Write-U16LE([System.IO.BinaryWriter]$Writer, [int]$Value) {
    $Writer.Write([byte]($Value -band 0xff))
    $Writer.Write([byte](($Value -shr 8) -band 0xff))
}

function Write-U32LE([System.IO.BinaryWriter]$Writer, [uint32]$Value) {
    $Writer.Write([byte]($Value -band 0xff))
    $Writer.Write([byte](($Value -shr 8) -band 0xff))
    $Writer.Write([byte](($Value -shr 16) -band 0xff))
    $Writer.Write([byte](($Value -shr 24) -band 0xff))
}

Require-Command ffmpeg

$inputPath = (Resolve-Path -LiteralPath $Input).Path
$videoOutPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($VideoOut)
$audioOutPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($AudioOut)
$rawPath = [System.IO.Path]::ChangeExtension($videoOutPath, ".raw")
$framesDir = [System.IO.Path]::Combine([System.IO.Path]::GetDirectoryName($videoOutPath), "_mjpg_frames")
$frameBytes = $Width * $Height * 2

Write-Host "[MEDIA] input: $inputPath"
Write-Host "[VIDEO] format: $Format"
Write-Host "[VIDEO] output: $videoOutPath"

if ($Format -eq "tbv") {
    Write-Host "[TBV] raw:   $rawPath"

    ffmpeg -y -i $inputPath `
        -vf "scale=${Width}:${Height}:flags=lanczos,fps=${Fps}" `
        -pix_fmt rgb565le `
        -f rawvideo `
        $rawPath

    $rawLength = (Get-Item -LiteralPath $rawPath).Length
    if (($rawLength % $frameBytes) -ne 0) {
        throw "raw size $rawLength is not aligned to frame size $frameBytes"
    }

    $frameCount = [uint32]($rawLength / $frameBytes)

    $out = [System.IO.File]::Open($videoOutPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
    $writer = [System.IO.BinaryWriter]::new($out)
    try {
        $writer.Write([byte[]][char[]]"TBV1")
        Write-U16LE $writer $Width
        Write-U16LE $writer $Height
        Write-U16LE $writer $Fps
        Write-U16LE $writer 0
        Write-U32LE $writer $frameCount
        $writer.Write((New-Object byte[] 16))

        $raw = [System.IO.File]::OpenRead($rawPath)
        try {
            $raw.CopyTo($out)
        } finally {
            $raw.Close()
        }
    } finally {
        $writer.Close()
        $out.Close()
    }

    Remove-Item -LiteralPath $rawPath

    Write-Host "[TBV] frames: $frameCount"
    Write-Host "[TBV] frame bytes: $frameBytes"
    Write-Host "[TBV] bitrate: $($frameBytes * $Fps) B/s"
} else {
    if (Test-Path -LiteralPath $framesDir) {
        Remove-Item -LiteralPath $framesDir -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $framesDir | Out-Null

    ffmpeg -y -i $inputPath `
        -vf "scale=${Width}:${Height}:flags=lanczos,fps=${Fps}" `
        -q:v $JpegQuality `
        -f image2 `
        (Join-Path $framesDir "frame_%06d.jpg")

    $frames = @(Get-ChildItem -LiteralPath $framesDir -Filter "frame_*.jpg" | Sort-Object Name)
    $frameCount = [uint32]$frames.Count
    if ($frameCount -eq 0) {
        throw "no JPG frames generated"
    }

    $out = [System.IO.File]::Open($videoOutPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
    $writer = [System.IO.BinaryWriter]::new($out)
    try {
        $writer.Write([byte[]][char[]]"MJPG")
        Write-U16LE $writer $Width
        Write-U16LE $writer $Height
        Write-U16LE $writer $Fps
        Write-U16LE $writer 0
        Write-U32LE $writer $frameCount
        $writer.Write((New-Object byte[] 16))

        foreach ($frame in $frames) {
            $bytes = [System.IO.File]::ReadAllBytes($frame.FullName)
            Write-U32LE $writer ([uint32]$bytes.Length)
            $writer.Write($bytes)
        }
    } finally {
        $writer.Close()
        $out.Close()
    }

    Remove-Item -LiteralPath $framesDir -Recurse -Force
    $totalBytes = (Get-Item -LiteralPath $videoOutPath).Length
    Write-Host "[MJPG] frames: $frameCount"
    Write-Host "[MJPG] avg frame: $([int](($totalBytes - 32 - 4 * $frameCount) / $frameCount)) bytes"
    Write-Host "[MJPG] avg bitrate: $([int](($totalBytes * $Fps) / $frameCount)) B/s"
}

if (-not $NoAudio) {
    Write-Host "[MP3] audio: $audioOutPath"
    ffmpeg -y -i $inputPath `
        -vn `
        -ac 1 `
        -ar 44100 `
        -b:a 96k `
        $audioOutPath
}

Write-Host "[DONE]"
