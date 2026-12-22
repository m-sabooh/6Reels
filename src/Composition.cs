using System;
using System.Runtime.InteropServices;
using Microsoft.Web.WebView2.Core;

// Only the initial methods of each Windows DirectComposition interface are
// needed to attach a WebView2 visual to the companion's own window.
sealed class Composition {
    [ComImport, Guid("C37EA93A-E7AA-450D-B16F-9746CB0407F3"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Device {
        void Commit();
        void WaitForCommitCompletion();
        void GetFrameStatistics(IntPtr stats);
        void CreateTargetForHwnd(IntPtr hwnd, bool top, out Target target);
        void CreateVisual(out Visual visual);
    }
    [ComImport, Guid("EACDD04C-117E-4E17-88F4-D1B12B0E3D89"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Target { void SetRoot(Visual root); }
    [ComImport, Guid("4D93059D-097B-4651-9A60-F0F25116E2F3"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Visual {}
    [DllImport("dcomp.dll", PreserveSig=false)]
    static extern void DCompositionCreateDevice(IntPtr dxgi, ref Guid iid, out Device device);

    readonly Device device;
    readonly Target target;
    readonly Visual root;
    public Composition(IntPtr window, CoreWebView2CompositionController browser) {
        var iid = typeof(Device).GUID;
        DCompositionCreateDevice(IntPtr.Zero, ref iid, out device);
        device.CreateTargetForHwnd(window, true, out target);
        device.CreateVisual(out root);
        target.SetRoot(root);
        browser.RootVisualTarget = root;
        device.Commit();
    }
}
