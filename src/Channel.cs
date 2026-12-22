using System;
using System.Runtime.InteropServices;
using System.Threading;
using System.Drawing;
using System.Drawing.Imaging;

// Layout is defined by Frame in channel.h. The handle is inherited by this
// process only, with no named IPC endpoint for other programs to open.
sealed unsafe class Channel : IDisposable {
    [DllImport("kernel32", SetLastError=true)] static extern IntPtr MapViewOfFile(IntPtr h, uint access, uint hi, uint lo, UIntPtr bytes);
    [DllImport("kernel32")] static extern bool UnmapViewOfFile(IntPtr address);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32")] static extern ulong GetTickCount64();
    public const int Width = 360, Height = 640;
    const int Size = Width*Height*4, Compact = 4;
    int* data;
    public Channel(IntPtr handle) {
        data = (int*)MapViewOfFile(handle, 6, 0, 0, (UIntPtr)(40+Size));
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
    public void Publish(Bitmap bitmap, int token, int heart, bool muted) {
        var bits = bitmap.LockBits(new Rectangle(0,0,Width,Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppPArgb);
        try {
            if (bits.Stride != Width*4 || Interlocked.CompareExchange(ref data[0], 1, 0) != 0) return;
            try {
                Buffer.MemoryCopy((void*)bits.Scan0, data+10, Size, Size);
                data[1]++;
                data[2] = Compact;
                data[3] = heart;
                data[4] = muted ? 1 : 0;
                data[5] = token;
            } finally { Volatile.Write(ref data[0], 0); }
        } finally { bitmap.UnlockBits(bits); }
    }
}
