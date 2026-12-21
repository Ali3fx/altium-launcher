// A WPF view hosted the way Altium Designer hosts its multi-board schematic: a WPF HwndSource
// as a child window (HwndWrapper) of a WinForms control, inside a top-level window. Draws a
// grid like the schematic's, pans with a right-button drag, logs the mouse messages the WPF
// window receives, and reports frames per second.
//   wpftest.exe [auto|wait [seconds]] [sw]
//   auto   pans by itself and prints frames per second (no mouse needed)
//   wait   waits for the mouse (right-drag pans), then exits after the given seconds
//   hidden creates the view while its host is hidden and shows it 1 s later (a tab)
//   panels adds two more WPF windows (more swap chains on one Direct3D device)
//   size W H  window size in pixels (default 1200 x 800)
//   sw     forces WPF software rendering (else the registry decides:
//          HKCU\Software\Microsoft\Avalon.Graphics\DisableHWAcceleration)
// Built with wine-mono's csc.exe against the WPF assemblies of Altium's .NET 10; run by wpftest.exe
// (wpfhost.c) with Altium's runtime in .\dotnet.
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Input;
using System.Windows.Media;
using WinForms = System.Windows.Forms;

class GridView : FrameworkElement
{
    public double OffsetX, OffsetY;
    public int Renders;
    Point? panFrom;
    static readonly Pen Minor = MakePen(Color.FromRgb(0x50, 0x38, 0x18), 1);
    static readonly Pen Major = MakePen(Color.FromRgb(0xC0, 0x70, 0x20), 1);
    static readonly Brush Box = MakeBrush(Color.FromRgb(0x20, 0x40, 0x80));
    static readonly Typeface Face = new Typeface("Arial");

    static Pen MakePen(Color c, double w) { var p = new Pen(new SolidColorBrush(c), w); p.Freeze(); return p; }
    static Brush MakeBrush(Color c) { var b = new SolidColorBrush(c); b.Freeze(); return b; }

    protected override void OnRender(DrawingContext dc)
    {
        Renders++;
        double w = ActualWidth, h = ActualHeight, step = 10;
        dc.DrawRectangle(Brushes.Black, null, new Rect(0, 0, w, h));
        double x0 = ((OffsetX % step) + step) % step, y0 = ((OffsetY % step) + step) % step;
        int i = 0;
        for (double x = x0; x < w; x += step, i++)
            dc.DrawLine(i % 10 == 0 ? Major : Minor, new Point(x, 0), new Point(x, h));
        i = 0;
        for (double y = y0; y < h; y += step, i++)
            dc.DrawLine(i % 10 == 0 ? Major : Minor, new Point(0, y), new Point(w, y));
        for (int bx = 0; bx < 6; bx++)
            for (int by = 0; by < 4; by++)
            {
                var r = new Rect(OffsetX + 60 + bx * 220, OffsetY + 60 + by * 200, 160, 120);
                dc.DrawRectangle(Box, Major, r);
                var t = new FormattedText("CART_" + (char)('A' + bx) + by, System.Globalization.CultureInfo.InvariantCulture,
                    FlowDirection.LeftToRight, Face, 14, Brushes.White, 1.0);
                dc.DrawText(t, new Point(r.X + 8, r.Y + 8));
            }
    }

    protected override void OnMouseRightButtonDown(MouseButtonEventArgs e)
    {
        Program.Log("WPF MouseRightButtonDown at " + e.GetPosition(this));
        panFrom = e.GetPosition(this);
        Program.Log("CaptureMouse: " + CaptureMouse());
        e.Handled = true;
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        if (panFrom == null) return;
        if (e.RightButton != MouseButtonState.Pressed) { Program.Log("WPF MouseMove: right button not pressed any more"); panFrom = null; return; }
        var p = e.GetPosition(this);
        OffsetX += p.X - panFrom.Value.X; OffsetY += p.Y - panFrom.Value.Y; panFrom = p;
        Program.Moves++;
        InvalidateVisual();
    }

    protected override void OnMouseRightButtonUp(MouseButtonEventArgs e)
    {
        Program.Log("WPF MouseRightButtonUp, " + Program.Moves + " pan moves");
        panFrom = null; ReleaseMouseCapture(); e.Handled = true;
    }

    protected override void OnLostMouseCapture(MouseEventArgs e) { Program.Log("WPF LostMouseCapture"); }
}

static class Program
{
    public static int Moves;
    static readonly Stopwatch Clock = Stopwatch.StartNew();
    public static void Log(string s) { Console.WriteLine("{0,8:F3} {1}", Clock.Elapsed.TotalSeconds, s); Console.Out.Flush(); }

    const int WM_MOUSEMOVE = 0x200, WM_RBUTTONDOWN = 0x204, WM_RBUTTONUP = 0x205, WM_CAPTURECHANGED = 0x215,
              WM_POINTERUPDATE = 0x245, WM_POINTERDOWN = 0x246, WM_POINTERUP = 0x247, WM_CONTEXTMENU = 0x7B,
              WM_MOUSEACTIVATE = 0x21, WM_PARENTNOTIFY = 0x210;
    static int rawMoves, rawMovesRight;

    static IntPtr Hook(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        switch (msg)
        {
            case WM_MOUSEMOVE: rawMoves++; if (((long)wParam & 2) != 0) rawMovesRight++; break;
            case WM_RBUTTONDOWN: Log("msg WM_RBUTTONDOWN"); break;
            case WM_RBUTTONUP: Log("msg WM_RBUTTONUP after " + rawMovesRight + " moves with MK_RBUTTON (" + rawMoves + " in all)"); break;
            case WM_CAPTURECHANGED: Log("msg WM_CAPTURECHANGED new " + lParam.ToString("x")); break;
            case WM_POINTERDOWN: Log("msg WM_POINTERDOWN"); break;
            case WM_POINTERUP: Log("msg WM_POINTERUP"); break;
            case WM_POINTERUPDATE: break;
            case WM_CONTEXTMENU: Log("msg WM_CONTEXTMENU"); break;
            case WM_MOUSEACTIVATE: Log("msg WM_MOUSEACTIVATE"); break;
            case 0x201: Log("msg WM_LBUTTONDOWN"); break;
            case 0x202: Log("msg WM_LBUTTONUP"); break;
        }
        return IntPtr.Zero;
    }

    [STAThread]
    static int Main(string[] args)
    {
        // "icon": what Altium's VaultExplorer CommonImagesManager does at start: the icon of an
        // empty file without extension, saved as PNG
        if (args.Length > 0 && args[0] == "icon")
        {
            var dir = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "wpftest-icon");
            System.IO.Directory.CreateDirectory(dir);
            var tmp = System.IO.Path.Combine(dir, "tmp"); System.IO.File.Create(tmp).Dispose();
            var icon = System.Drawing.Icon.ExtractAssociatedIcon(tmp);
            Log("icon " + (icon == null ? "null" : icon.Width + "x" + icon.Height));
            var png = System.IO.Path.Combine(dir, ".png");
            using (var f = System.IO.File.Create(png)) icon.ToBitmap().Save(f, System.Drawing.Imaging.ImageFormat.Png);
            Log("saved " + new System.IO.FileInfo(png).Length + " bytes");
            return 0;
        }
        bool auto = args.Length > 0 && args[0] == "auto", wait = args.Length > 0 && args[0] == "wait";
        double seconds = (auto || wait) && args.Length > 1 && double.TryParse(args[1], out var s) ? s : (Array.IndexOf(args, "fps") >= 0 ? 7 : 5);
        if (Array.IndexOf(args, "sw") >= 0) RenderOptions.ProcessRenderMode = RenderMode.SoftwareOnly;
        // "hidden": the view is created while its host is hidden (a tab not in front) and shown 1 s later
        bool hidden = Array.IndexOf(args, "hidden") >= 0;
        // "panels": two more WPF windows, like Altium's WPF panels (more swap chains on one device)
        bool panels = Array.IndexOf(args, "panels") >= 0;

        int fw = 1200, fh = 800; int si = Array.IndexOf(args, "size"); if (si >= 0 && si + 2 < args.Length) { fw = int.Parse(args[si + 1]); fh = int.Parse(args[si + 2]); }
        var form = new WinForms.Form { Text = "WPF probe", Width = fw, Height = fh, StartPosition = WinForms.FormStartPosition.Manual, Left = 80, Top = 80 };
        if (Array.IndexOf(args, "big") >= 0) { form.Left = 0; form.Top = 0; form.Width = WinForms.Screen.PrimaryScreen.WorkingArea.Width; form.Height = WinForms.Screen.PrimaryScreen.WorkingArea.Height; }
        var host = new WinForms.Panel { Dock = WinForms.DockStyle.Fill, Visible = !hidden };
        form.Controls.Add(host);
        // "late": the window is shown 1 s after the view drew its first frame, which then had nowhere to go
        bool late = Array.IndexOf(args, "late") >= 0;
        if (!late) form.Show(); else { var _ = host.Handle; }
        if (panels)
            for (int k = 0; k < 2; k++)
            {
                var side = new WinForms.Form { Text = "WPF panel " + k, Width = 300, Height = 300, StartPosition = WinForms.FormStartPosition.Manual, Left = 1300, Top = 80 + k * 320 };
                var sideHost = new WinForms.Panel { Dock = WinForms.DockStyle.Fill };
                side.Controls.Add(sideHost); side.Show();
                var sp = new HwndSourceParameters("WPF panel") { ParentWindow = sideHost.Handle, WindowStyle = 0x40000000 | 0x10000000, Width = 280, Height = 260 };
                new HwndSource(sp) { RootVisual = new GridView() };
            }

        // "eh": like Altium's multi-board editor, a WinForms ElementHost on a LightGray form,
        // with transparent WPF content around a centred sheet: the grey must show around it
        if (Array.IndexOf(args, "eh") >= 0)
        {
            form.BackColor = System.Drawing.Color.LightGray;
            var root = new System.Windows.Controls.Grid { Background = Brushes.Transparent };
            root.Children.Add(new System.Windows.Controls.Border { Width = 400, Height = 260, Background = Brushes.White,
                BorderBrush = Brushes.Black, BorderThickness = new Thickness(1) });
            // "fps": zooms a canvas of 600 shapes every frame, like zooming the multi-board view,
            // and logs the frame rate
            if (Array.IndexOf(args, "fps") >= 0)
            {
                var cv = new System.Windows.Controls.Canvas { Width = 1200, Height = 800 };
                for (int i = 0; i < 600; i++)
                {
                    var r = new System.Windows.Shapes.Rectangle { Width = 30, Height = 20,
                        Fill = (i % 3 == 0) ? Brushes.SkyBlue : Brushes.White, Stroke = Brushes.Purple, StrokeThickness = 1 };
                    System.Windows.Controls.Canvas.SetLeft(r, (i % 30) * 40);
                    System.Windows.Controls.Canvas.SetTop(r, (i / 30) * 40);
                    cv.Children.Add(r);
                }
                var sc = new ScaleTransform(1, 1, 300, 200);
                cv.RenderTransform = sc;
                root.Children.Add(cv);
                int zframes = 0; var zw = System.Diagnostics.Stopwatch.StartNew(); double worst = 0, last = 0;
                System.Windows.Media.CompositionTarget.Rendering += (o, e) =>
                {
                    double t = zw.Elapsed.TotalSeconds;
                    sc.ScaleX = sc.ScaleY = 1.0 + 0.5 * Math.Sin(t * 2);
                    if (t > 1 && t < 5) { zframes++; if (last > 0) worst = Math.Max(worst, t - last); }
                    last = t;
                    if (t >= 5 && zframes >= 0) { Log(string.Format("fps {0:F1}, worst frame {1:F0} ms", zframes / 4.0, worst * 1000)); zframes = -1000000; }
                };
            }
            // "anim": a small box that moves, so WPF presents only the rectangles that change
            if (Array.IndexOf(args, "anim") >= 0)
            {
                var box = new System.Windows.Shapes.Rectangle { Width = 30, Height = 30, Fill = Brushes.Red,
                    HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
                root.Children.Add(box);
                int step = 0;
                var mv = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
                mv.Tick += (o, e) => { step++; box.Margin = new Thickness(40 + (step % 20) * 8, 40, 0, 0); };
                mv.Start();
            }
            var eh = new System.Windows.Forms.Integration.ElementHost { Dock = WinForms.DockStyle.Fill, Child = root };
            host.Controls.Add(eh);
            Log("element host " + eh.Handle.ToString("x") + ", back color " + eh.BackColor + ", transparent " + eh.BackColorTransparent);
            if (hidden)
            {
                var hs = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
                hs.Tick += (o, e) => { hs.Stop(); host.Visible = true; Log("host shown"); };
                hs.Start();
            }
            if (Array.IndexOf(args, "inval") >= 0)
            {
                var iv = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
                iv.Tick += (o, e) => { iv.Stop(); var src = (HwndSource)PresentationSource.FromVisual(root);
                    RedrawWindow(src.Handle, IntPtr.Zero, IntPtr.Zero, 0x1 | 0x80); Log("invalidated " + src.Handle.ToString("x")); };
                iv.Start();
            }
            if (Array.IndexOf(args, "resize") >= 0)
            {
                var rs = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
                rs.Tick += (o, e) => { rs.Stop(); form.Width += 60; Log("resized"); };
                rs.Start();
            }
            var q = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(seconds) };
            q.Tick += (o, e) => { Log("done"); WinForms.Application.Exit(); };
            q.Start();
            if (late)
            {
                var sf = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
                sf.Tick += (o, e) => { sf.Stop(); form.Show(); Log("form shown"); };
                sf.Start(); WinForms.Application.Run();
            }
            else { form.Shown += (o, e) => Log("form shown"); WinForms.Application.Run(form); }
            return 0;
        }

        var view = new GridView();
        var p = new HwndSourceParameters("WPF view") { ParentWindow = host.Handle, WindowStyle = 0x40000000 | 0x10000000 | 0x02000000 /* CHILD|VISIBLE|CLIPCHILDREN */,
                                                       Width = host.ClientSize.Width, Height = host.ClientSize.Height };
        var source = new HwndSource(p) { RootVisual = view };
        source.AddHook(Hook);
        host.Resize += (o, e) => MoveWindow(source.Handle, 0, 0, host.ClientSize.Width, host.ClientSize.Height, true);
        if (hidden)
        {
            var show = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
            show.Tick += (o, e) => { show.Stop(); host.Visible = true; Log("host shown"); };
            show.Start();
        }

        Log("windows: form " + form.Handle.ToString("x") + ", host " + host.Handle.ToString("x") + ", WPF view " + source.Handle.ToString("x"));
        int tier = RenderCapability.Tier >> 16;
        Log("render tier " + tier + ", process render mode " + RenderOptions.ProcessRenderMode + ", target render mode " + source.CompositionTarget.RenderMode);

        int frames = 0; CompositionTarget.Rendering += (o, e) => frames++;
        var timer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        int lastRenders = 0, lastFrames = 0;
        timer.Tick += (o, e) =>
        {
            if (auto || view.Renders - lastRenders > 1)
                Log("per second: " + (view.Renders - lastRenders) + " OnRender, " + (frames - lastFrames) + " composition frames, tier " + (RenderCapability.Tier >> 16));
            lastRenders = view.Renders; lastFrames = frames;
        };
        timer.Start();

        if (auto)
        {
            var start = Clock.Elapsed.TotalSeconds;
            CompositionTarget.Rendering += (o, e) =>
            {
                view.OffsetX += 3; view.OffsetY += 2; view.InvalidateVisual();
                if (Clock.Elapsed.TotalSeconds - start > seconds) { Log("done, " + view.Renders + " renders"); WinForms.Application.Exit(); }
            };
        }
        if (wait)
        {
            var quit = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(seconds) };
            quit.Tick += (o, e) => { Log("done, " + view.Renders + " renders, offset " + view.OffsetX + "," + view.OffsetY); WinForms.Application.Exit(); };
            quit.Start();
        }
        if (late)
        {
            var showForm = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
            showForm.Tick += (o, e) => { showForm.Stop(); form.Show(); Log("form shown"); };
            showForm.Start();
            form.FormClosed += (o, e) => WinForms.Application.Exit();
            WinForms.Application.Run();
        }
        else WinForms.Application.Run(form);
        return 0;
    }

    [DllImport("user32.dll")] static extern bool RedrawWindow(IntPtr h, IntPtr rect, IntPtr rgn, uint flags);
    [DllImport("user32.dll")] static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool repaint);
}
