using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;

sealed class Host : Form {
    const string Home = "https://www.instagram.com/reels/";
#if FIXTURE
    static readonly string Root = Fixture.Profile;
#else
    static readonly string Root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"6Reels");
#endif
    static readonly string Consent = Path.Combine(Root, "viewing.enabled");
    readonly Channel pipe;
    readonly Label status = new Label();
    readonly FlowLayoutPanel tools = new FlowLayoutPanel();
    CoreWebView2Controller controller;
    CoreWebView2CompositionController player;
    CoreWebView2 web;
    Composition composition;
    bool stopped, muted, ready;
    int epoch;
    string script;
    string reason;
    protected override bool ShowWithoutActivation => !ShowInTaskbar;

    [STAThread]
    static int Main(string[] args) {
        bool view = args.Length == 2 && args[0] == "--view";
        if (!view && args.Length != 0) return 1;
#if FIXTURE
        return Fixture.Run(args);
#else
        try {
            using (var single = new Mutex(true, @"Local\6Reels-Profile", out bool acquired)) {
                if (!acquired) {
                    if (!view) MessageBox.Show("Close the in-game viewer before opening setup.", "6Reels");
                    return 21;
                }
                Directory.CreateDirectory(Root);
                if (view && !File.Exists(Consent)) return 20;
                if (!view) File.Delete(Consent);
                Application.EnableVisualStyles();
                using (var channel = view ? new Channel(new IntPtr(long.Parse(args[1]))) : null)
                using (var form = new Host(channel)) Application.Run(form);
                return 0;
            }
        } catch (Exception ex) {
            if (!view) MessageBox.Show("Setup could not start. Check the Edge WebView2 Runtime and folder permissions.\n"+ex.Message, "6Reels");
            return 22;
        }
#endif
    }

    public Host(Channel channel) {
        pipe = channel;
        Text = "6Reels   /   Instagram";
        BackColor = Color.FromArgb(19,20,29);
        ForeColor = Color.White;
        Font = new Font("Segoe UI", 10);
        AutoScaleMode = AutoScaleMode.None;
        if (pipe != null) {
            FormBorderStyle = FormBorderStyle.None;
            ShowInTaskbar = false;
            StartPosition = FormStartPosition.Manual;
            Location = new Point(-16000,-16000);
            ClientSize = new Size(Channel.Width,Channel.Height);
        } else {
            StartPosition = FormStartPosition.CenterScreen;
            MinimumSize = new Size(640,560);
            ClientSize = new Size(630, Math.Min(940, Screen.PrimaryScreen.WorkingArea.Height-80));
            tools.SetBounds(14,10,600,44);
            tools.Enabled = false;
            Add("Open Reels", (s,e) => web.Navigate(Home));
            Add("Sign out", SignOut);
            Add("Clear profile", ClearProfile);
            Add("Enable viewing", EnableViewing, true);
            Controls.Add(tools);
            status.SetBounds(18,58,ClientSize.Width-36,46);
            status.Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top;
            status.Text = "Opening Instagram in the dedicated 6Reels profile...";
            Controls.Add(status);
        }
        Shown += Start;
        Resize += (s,e) => { if (controller != null && !stopped) controller.Bounds = ViewBounds(); };
        FormClosing += (s,e) => {
            stopped = true;
            if (web != null) web.IsMuted = true;
            controller?.Close();
            GC.KeepAlive(composition);
        };
    }
    void Add(string name, EventHandler click, bool primary=false) {
        var b = new Button {Text=name, AutoSize=true, Height=37, Padding=new Padding(8,3,8,3),
            FlatStyle=FlatStyle.Flat, BackColor=primary ? Color.FromArgb(184,28,83) : Color.FromArgb(46,47,63)};
        b.FlatAppearance.BorderSize = 0;
        b.Click += click;
        tools.Controls.Add(b);
    }
    Rectangle ViewBounds() => pipe == null ? new Rectangle(0,104,ClientSize.Width, Math.Max(1,ClientSize.Height-104)) : ClientRectangle;

    async void SignOut(object sender, EventArgs e) {
        tools.Enabled = false;
        try {
            web.IsMuted = true;
            web.Stop();
            await web.Profile.ClearBrowsingDataAsync(CoreWebView2BrowsingDataKinds.Cookies);
            MessageBox.Show(this,"Signed out on this PC. Other Instagram sessions are unchanged.", "6Reels");
            Close();
        } catch { status.Text = "Could not sign out. Close setup and try again."; tools.Enabled = true; }
    }
    async void ClearProfile(object sender, EventArgs e) {
        if (MessageBox.Show(this,"Delete cookies, sign-in and browsing data for 6Reels on this PC?", "Clear profile",
                MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
        tools.Enabled = false;
        try {
            web.IsMuted = true;
            web.Stop();
            await web.Profile.ClearBrowsingDataAsync();
            MessageBox.Show(this,"6Reels browsing data cleared. Reopen setup to sign in.", "6Reels");
            Close();
        } catch { status.Text = "Could not clear browsing data. Close setup and try again."; tools.Enabled = true; }
    }
    async void EnableViewing(object sender, EventArgs e) {
        tools.Enabled = false;
        try {
            int before = epoch;
            var info = await Inspect(0,0);
            if (before != epoch || info == null || stopped) {
                status.Text = reason ?? "The page changed. Wait for playback and try again.";
                return;
            }
            File.WriteAllText(Consent,"Enabled by the desktop viewer");
            Close();
        } catch { status.Text = "Unable to enable viewing. Check the current page and try again."; }
        finally { if (!IsDisposed) tools.Enabled = true; }
    }
    static bool Instagram(string url) => Uri.TryCreate(url,UriKind.Absolute,out var uri) && uri.Scheme == "https"
        && uri.IsDefaultPort && uri.Host == "www.instagram.com" && uri.UserInfo.Length == 0;
    static bool Reels(string url) => Instagram(url) && Regex.IsMatch(new Uri(url).AbsolutePath, @"^/(?:reels|reels?/[A-Za-z0-9_-]+)/?$");

    void Halt(bool prompt) {
        if (stopped) return;
        stopped = true;
        web.IsMuted = true;
        try { if (prompt) File.Delete(Consent); }
        finally { pipe.Blank(prompt ? 2 : 3); }
        web.Stop();
    }
    async void Start(object sender, EventArgs e) {
        try {
            using (var reader = new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("player.js")))
                script = reader.ReadToEnd();
            var profile = Path.Combine(Root,"WebView2");
            var options = pipe == null ? null : new CoreWebView2EnvironmentOptions("--autoplay-policy=no-user-gesture-required");
            var env = await CoreWebView2Environment.CreateAsync(null,profile,options);
            if (stopped) return;
            if (pipe == null) controller = await env.CreateCoreWebView2ControllerAsync(Handle);
            else {
                player = await env.CreateCoreWebView2CompositionControllerAsync(Handle);
                controller = player;
                composition = new Composition(Handle,player);
            }
            if (stopped) { controller.Close(); return; }
            controller.Bounds = ViewBounds();
            if (player != null) controller.ZoomFactor = Channel.Width / 540.0;
            controller.IsVisible = true;
            controller.AllowExternalDrop = false;
            web = controller.CoreWebView2;
            web.IsMuted = pipe != null;
            var settings = web.Settings;
            settings.AreHostObjectsAllowed = settings.IsWebMessageEnabled = false;
            settings.IsPasswordAutosaveEnabled = settings.IsGeneralAutofillEnabled = false;
            settings.AreDevToolsEnabled = settings.AreDefaultContextMenusEnabled = false;
            settings.AreBrowserAcceleratorKeysEnabled = settings.IsStatusBarEnabled = false;
            settings.AreDefaultScriptDialogsEnabled = false;
            web.NewWindowRequested += (s,a) => a.Handled = true;
            web.DownloadStarting += (s,a) => a.Cancel = true;
            web.PermissionRequested += (s,a) => a.State = CoreWebView2PermissionState.Deny;
            web.LaunchingExternalUriScheme += (s,a) => a.Cancel = true;
            web.NavigationStarting += (s,a) => {
                ++epoch;
                ready = false;
                if (pipe != null) { web.IsMuted = true; pipe.Blank(0); }
                if (!Instagram(a.Uri) || (pipe != null && !Reels(a.Uri))) {
                    a.Cancel = true;
                    if (pipe != null) Halt(true);
                    else status.Text = "Only https://www.instagram.com is allowed. Use Instagram sign-in.";
                }
            };
            web.SourceChanged += (s,a) => {
                ++epoch;
                if (pipe != null && !Reels(web.Source)) Halt(true);
            };
            web.NavigationCompleted += (s,a) => {
                ready = a.IsSuccess;
                if (pipe == null) {
                    status.Text = ready && Instagram(web.Source)
                        ? "https://www.instagram.com   |   Sign in and open Reels. Enable viewing to allow the in-game phone to show videos and close setup."
                        : "Instagram did not load. Check the connection and select Open Reels.";
                    tools.Enabled = true;
                } else if (!ready) Halt(false);
            };
            web.ProcessFailed += (s,a) => { if (pipe != null) Halt(false); };
#if FIXTURE
            Fixture.Attach(web);
#endif
            web.Navigate(Home);
            if (pipe != null) await StreamFrames();
        } catch (Exception ex) {
#if FIXTURE
            Fixture.Report(ex.ToString());
#endif
            if (stopped) return;
            if (pipe == null) status.Text = "WebView2 failed to start. Check the installed runtime. " + ex.Message;
            else if (web != null) Halt(false);
            else Close();
        }
    }

    async Task<int[]> Inspect(int action, int token) {
        reason = "Open Reels and wait for the page to finish loading.";
        if (!ready || !Reels(web.Source) || stopped) return null;
        string audio = pipe == null ? "null" : muted ? "true" : "false";
        var result = await web.ExecuteScriptAsync("("+script+")("+action+","+token+","+audio+")");
        if (stopped || !Reels(web.Source)) return null;
        switch (result.Trim('"')) {
            case "blocked":
                reason = "A sign-in prompt, menu or dialog is visible. Finish sign-in and close any popups.";
                if (pipe != null) Halt(true);
                return null;
            case "novideo": reason = "No video found on this page. Select Open Reels and start a video."; return null;
            case "multiple": reason = "Several videos are visible. Center one Reel and try again."; return null;
            case "covered": reason = "An overlay covers the player. Close it and retry."; return null;
            case "waiting": reason = "Video is paused, loading or partly off-screen. Start playback and center the Reel."; return null;
        }
        reason = "Could not verify the video. Reopen Reels and try again.";
        var parts = result.Trim('"').Split(',');
        if (parts.Length != 10) return null;
        var info = new int[10];
        for (int i=0; i<info.Length; ++i) if (!int.TryParse(parts[i],out info[i]) || info[i]<0) return null;
        if (info[0]==0 || info[1]>4 || info[6]>8192 || info[7]>8192 || info[4]<100 || info[5]<100 ||
            (long)info[2]+info[4]>info[6] || (long)info[3]+info[5]>info[7]) return null;
        return info;
    }
    static void Fit(Stream stream, Bitmap output, int[] v) {
        stream.Position = 0;
        using (var image = Image.FromStream(stream))
        using (var g = Graphics.FromImage(output)) {
            float sx = (float)image.Width/v[6], sy = (float)image.Height/v[7];
            var source = new RectangleF(v[2]*sx,v[3]*sy,v[4]*sx,v[5]*sy);
            float scale = Math.Min(output.Width/source.Width,output.Height/source.Height);
            float w = source.Width*scale, h = source.Height*scale;
            g.Clear(Color.Black);
            g.DrawImage(image, new RectangleF((output.Width-w)/2,(output.Height-h)/2,w,h), source, GraphicsUnit.Pixel);
        }
    }
    // One capture at a time. Validate each completed image, then start the
    // next preview before fitting this one. Neither stream is used twice.
    async Task StreamFrames() {
        var timer = Stopwatch.StartNew();
        long scrollUntil = 0, deadline = 0, finishUntil = 0;
        using (var frame = new Bitmap(Channel.Width,Channel.Height,PixelFormat.Format32bppPArgb))
        using (var first = new MemoryStream(256*1024))
        using (var second = new MemoryStream(256*1024)) {
            var bytes = first;
            int capturedEpoch = -1, capturedToken = 0;
            long previousCapture = 0;
            while (!stopped) {
                if (pipe.Closing) {
                    web.IsMuted = true;
                    pipe.Blank(0);
                    long remaining = finishUntil - timer.ElapsedMilliseconds;
                    if (remaining > 0) await Task.Delay((int)remaining);
                    Close();
                    return;
                }
                if (pipe.Expired) { Close(); return; }
                var start = timer.ElapsedMilliseconds;
                int before = epoch;
                long cmd = pipe.Take();
                int action = (int)cmd, token = (int)(cmd >> 32);
                if (action == 4) muted = !muted;
                bool measuring = pipe.Measuring;
                long check = measuring ? Stopwatch.GetTimestamp() : 0;
                var meta = await Inspect(start >= scrollUntil ? action : 0, token);
                if (measuring) {
                    pipe.Stats.Checks++;
                    pipe.Stats.CheckTicks += Stopwatch.GetTimestamp() - check;
                }
                if (stopped) return;
                if (pipe.Closing) continue;
                if (meta == null || before != epoch || action == 1 || action == 2) {
                    capturedEpoch = -1;
                    pipe.Blank(0);
                    web.IsMuted = true;
                    if (meta != null && before == epoch) {
                        scrollUntil = start+850;
                        var point = new Point((meta[2]+meta[4]/2)*ClientSize.Width/meta[6],(meta[3]+meta[5]/2)*ClientSize.Height/meta[7]);
                        player.SendMouseInput(CoreWebView2MouseEventKind.Wheel,0,unchecked((uint)(action == 1 ? -120 : 120)),point);
                        await Task.Delay(120);
                    } else await Task.Delay(70);
                    continue;
                }
                if (action == 3 && meta[0] == token && meta[1] == 3 && meta[8] > 0 && meta[8] < meta[6]
                    && meta[9] > 0 && meta[9] < meta[7] && timer.ElapsedMilliseconds-start < 150) {
                    var target = new Point(meta[8]*ClientSize.Width/meta[6],meta[9]*ClientSize.Height/meta[7]);
                    player.SendMouseInput(CoreWebView2MouseEventKind.Move,0,0,target);
                    player.SendMouseInput(CoreWebView2MouseEventKind.LeftButtonDown,CoreWebView2MouseEventVirtualKeys.LeftButton,0,target);
                    player.SendMouseInput(CoreWebView2MouseEventKind.LeftButtonUp,0,0,target);
                    player.SendMouseInput(CoreWebView2MouseEventKind.Leave,0,0,Point.Empty);
                    finishUntil = timer.ElapsedMilliseconds + 2500;
                }
                var completed = bytes;
                bytes = bytes == first ? second : first;
                bytes.SetLength(0);
                long captureStart = measuring ? Stopwatch.GetTimestamp() : 0;
                Task capture = web.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Jpeg,bytes);
                if (capturedEpoch == epoch && capturedToken == meta[0]) {
                    long fit = measuring ? Stopwatch.GetTimestamp() : 0;
                    Fit(completed,frame,meta);
                    if (measuring) {
                        pipe.Stats.Fits++;
                        pipe.Stats.FitTicks += Stopwatch.GetTimestamp() - fit;
                    }
                    web.IsMuted = muted;
                    pipe.Publish(frame, meta[0], meta[1], muted, measuring ? previousCapture : 0);
                } else {
                    pipe.Blank(0);
                    web.IsMuted = true;
                }
                capturedToken = meta[0];
                capturedEpoch = before;
                long waitStart = measuring ? Stopwatch.GetTimestamp() : 0;
                await capture;
                previousCapture = captureStart;
                if (measuring) {
                    pipe.Stats.Captures++;
                    long complete = Stopwatch.GetTimestamp();
                    pipe.Stats.CaptureTicks += complete - captureStart;
                    pipe.Stats.WaitTicks += complete - waitStart;
                }
                long now = timer.ElapsedMilliseconds;
                deadline = Math.Max(deadline + 33, now);
                int delay = (int)(deadline - now);
                if (delay > 0) await Task.Delay(delay);
            }
        }
    }
}
