using System;
using System.Runtime.InteropServices;
using System.Threading;
using System.Drawing;
using System.Drawing.Imaging;
using System.Diagnostics;

// Layout is defined by Frame in channel.h. The handle is inherited by this
// process only, with no named IPC endpoint for other programs to open.
sealed unsafe class Channel : IDisposable {
    [DllImport("kernel32", SetLastError=true)] static extern IntPtr MapViewOfFile(IntPtr h, uint access, uint hi, uint lo, UIntPtr bytes);
    [DllImport("kernel32")] static extern bool UnmapViewOfFile(IntPtr address);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32")] static extern ulong GetTickCount64();
    public const int Width = 360, Height = 640;
    const int Size = Width*Height*4, Compact = 4;
    const int MeasureOffset = 40 + 512*910*4;
    [StructLayout(LayoutKind.Sequential)]
    public struct PreviewStats {
        public long Checks, CheckTicks, Captures, CaptureTicks, WaitTicks, Fits, FitTicks, PublishTicks, Busy, CaptureStart;
    }
    public PreviewStats Stats;
    readonly long* measure;
    public bool Measuring => measure != null && Volatile.Read(ref *measure) == 1;
    int* data;
    public Channel(IntPtr handle) {
        data = (int*)MapViewOfFile(handle, 6, 0, 0, (UIntPtr)(MeasureOffset+8+sizeof(PreviewStats)));
        if (data != null) measure = (long*)((byte*)data + MeasureOffset);
        else data = (int*)MapViewOfFile(handle, 6, 0, 0, (UIntPtr)(40+Size));
        CloseHandle(handle);
        if (data == null) throw new InvalidOperationException();
    }
    public void Dispose() {
        if (data != null) UnmapViewOfFile((IntPtr)data);
        data = null;
    }
    public long Take() => Interlocked.Exchange(ref *(long*)(data+6), 0);
    ulong Heartbeat => (ulong)Interlocked.Read(ref *(long*)(data+8));
    public bool Closing => Heartbeat == 0;
    public bool Expired {
        get {
            ulong last = Heartbeat;
            return last != 0 && GetTickCount64() - last > 2500;
        }
    }
    public void Blank(int state) {
        if (Interlocked.CompareExchange(ref data[0], 1, 0) != 0) return;
        try {
            if (data[2] == Compact) for (int i=0; i<Size/4; i++) data[10+i] = 0;
            data[2] = state;
            data[3] = data[5] = 0;
        } finally { Volatile.Write(ref data[0], 0); }
    }
    public void Publish(Bitmap bitmap, int token, int heart, bool muted, long captureStart) {
        long start = captureStart == 0 ? 0 : Stopwatch.GetTimestamp();
        var bits = bitmap.LockBits(new Rectangle(0,0,Width,Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppPArgb);
        try {
            if (bits.Stride != Width*4) return;
            if (Interlocked.CompareExchange(ref data[0], 1, 0) != 0) {
                if (start != 0) Stats.Busy++;
                return;
            }
            try {
                Buffer.MemoryCopy((void*)bits.Scan0, data+10, Size, Size);
                data[1]++;
                data[2] = Compact;
                data[3] = heart;
                data[4] = muted ? 1 : 0;
                data[5] = token;
                if (start != 0) {
                    Stats.PublishTicks += Stopwatch.GetTimestamp() - start;
                    Stats.CaptureStart = captureStart;
                    *(PreviewStats*)(measure+1) = Stats;
                }
            } finally { Volatile.Write(ref data[0], 0); }
        } finally { bitmap.UnlockBits(bits); }
    }
}
