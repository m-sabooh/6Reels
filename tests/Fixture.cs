using System;
using System.IO;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;

static class Fixture {
    public static readonly string Profile = Path.GetFullPath("test-profile");
    public static void Report(string text) => File.AppendAllText("fixture.log", text + Environment.NewLine);
    public static int Run(string[] args) {
        if (args.Length != 0 && Environment.GetEnvironmentVariable("SIXREELS_TEST_BUSY") == "1") return 21;
        Application.EnableVisualStyles();
        if (args.Length == 0) {
            Directory.CreateDirectory(Profile);
            var consent = Path.Combine(Profile,"viewing.enabled");
            File.Delete(consent);
            using (var form = new Host(null) {ShowInTaskbar=false, StartPosition=FormStartPosition.Manual, Location=new Point(-16000,-16000)})
            using (var timer = new Timer {Interval=500}) {
                var toolbar = form.Controls.OfType<FlowLayoutPanel>().Single();
                var button = toolbar.Controls.OfType<Button>().Last();
                int count = 0;
                timer.Tick += (s,e) => {
                    if (++count > 40) { form.Close(); return; }
                    if (!toolbar.Enabled) return;
                    using (var bar = new Bitmap(form.ClientSize.Width,104))
                    using (var g = Graphics.FromImage(bar)) {
                        g.Clear(form.BackColor);
                        foreach (Control control in form.Controls) control.DrawToBitmap(bar,control.Bounds);
                        bar.Save("setup.png");
                    }
                    if (button.Right > toolbar.Width || button.Bottom > toolbar.Height) {
                        Report("Clipped setup buttons");
                        form.Close(); return;
                    }
                    button.PerformClick();
                };
                timer.Start();
                Application.Run(form);
            }
            return File.Exists(consent) ? 0 : 1;
        }
        using (var channel = new Channel(new IntPtr(long.Parse(args[1]))))
        using (var form = new Host(channel)) Application.Run(form);
        return 0;
    }
    public static void Attach(CoreWebView2 web) {
        web.AddWebResourceRequestedFilter("*",CoreWebView2WebResourceContext.All);
        web.WebResourceRequested += (s,e) => {
            var bytes = e.Request.Uri == "https://www.instagram.com/reels/" ?
                System.Text.Encoding.UTF8.GetBytes(File.ReadAllText("fixture.html").Replace("<main>",
                    Environment.GetEnvironmentVariable("SIXREELS_CASE") == "reject" ? "<main data-reject>" : "<main>")) : new byte[0];
            e.Response = web.Environment.CreateWebResourceResponse(new MemoryStream(bytes),200,"OK","Content-Type: text/html");
        };
        web.NavigationCompleted += (s,e) => Report("Simulated page loaded " + e.IsSuccess);
        web.IsMutedChanged += (s,e) => Report(web.IsMuted ? "browser muted" : "browser audible");
        web.DocumentTitleChanged += (s,e) => Report(web.DocumentTitle);
    }
}
