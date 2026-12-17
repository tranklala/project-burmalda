param(
    [Parameter(Mandatory = $true)][int]$ProcessId,
    [Parameter(Mandatory = $true)][string]$Out
)

Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @"
using System;
using System.Drawing;
using System.Runtime.InteropServices;

public class GameWindowCapture {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll")]
    public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, int flags);

    public static Bitmap Capture(IntPtr hwnd) {
        RECT rect;
        GetClientRect(hwnd, out rect);
        int width = Math.Max(1, rect.Right - rect.Left);
        int height = Math.Max(1, rect.Bottom - rect.Top);
        Bitmap bitmap = new Bitmap(width, height);
        using (Graphics graphics = Graphics.FromImage(bitmap)) {
            IntPtr hdc = graphics.GetHdc();
            PrintWindow(hwnd, hdc, 2);
            graphics.ReleaseHdc(hdc);
        }
        return bitmap;
    }
}
"@

$process = Get-Process -Id $ProcessId -ErrorAction Stop
$bitmap = [GameWindowCapture]::Capture($process.MainWindowHandle)
$bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output "$Out $($bitmap.Width)x$($bitmap.Height)"
$bitmap.Dispose()
