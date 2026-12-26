// Two WPF panels in one place, as Altium Designer's tabbed side panels are: each a WPF
// HwndSource (ElementHost) inside its own page window inside one container, only one page
// shown at a time. "Properties" is green, "Components" is red. Runs the steps Altium runs
// (switch tab, resize the container, pause drawing around the resize, change the content)
// and after each prints "SHOT <step>" and leaves the window alone, so that a script can look
// at the screen: the panel has to be green, with a white box in its corner.
//   wpfpanels.exe [b-first] [b-software] [settle <ms>] [step ...]      default: every step
//   b-first     the hidden page's WPF window is made first
//   b-software  the hidden page is drawn by WPF in software, so its picture is in the
//               window's own pixels, under the view of the page in front: wherever that
//               view has a gap, red shows (what Altium's Properties panel showed of the
//               Components panel)
// Built and run like wpftest (see wpftest.cs).
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using WinForms = System.Windows.Forms;

class ProbeForm : WinForms.Form
{
    protected override bool ShowWithoutActivation { get { return true; } }
    protected override WinForms.CreateParams CreateParams
    {
        get { var cp = base.CreateParams; cp.ExStyle |= 0x08000000 | 0x8; /* NOACTIVATE | TOPMOST */ return cp; }
    }
}

static class Program
{
    const int WM_SETREDRAW = 0xB;
    [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool RedrawWindow(IntPtr h, IntPtr rect, IntPtr rgn, uint flags);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] static extern int GetWindowLongW(IntPtr h, int index);
    [DllImport("user32.dll")] static extern int SetWindowLongW(IntPtr h, int index, int value);

    static void Log(string s) { Console.WriteLine(s); Console.Out.Flush(); }

    static WinForms.Form form;
    static WinForms.Panel dock, pageA, pageB;
    static Border boxA, boxB;
    static int settle = 1500;
    static bool bSoftware;
    const int DX = 500, DW = 496, DH = 596;

    static WinForms.Panel MakePage(string name, Color color, out Border box)
    {
        var page = new WinForms.Panel { Left = 0, Top = 0, Width = dock.Width, Height = DH, Visible = false,
                                        BackColor = System.Drawing.Color.FromArgb(40, 40, 40) };
        var root = new Grid { Background = new SolidColorBrush(color) };
        box = new Border { Width = 60, Height = 40, Background = Brushes.White, Margin = new Thickness(20, 20, 0, 0),
                           HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
        root.Children.Add(box);
        var eh = new WinForms.Integration.ElementHost { Dock = WinForms.DockStyle.Fill, Child = root };
        page.Controls.Add(eh);
        dock.Controls.Add(page);
        if (bSoftware && name == "components")
        {
            // the WPF window exists only once the element is loaded
            root.Loaded += (sender, e) =>
            {
                var source = PresentationSource.FromVisual(root) as System.Windows.Interop.HwndSource;
                if (source != null) source.CompositionTarget.RenderMode = System.Windows.Interop.RenderMode.SoftwareOnly;
                Log("components drawn in software: " + (source != null));
            };
        }
        Log("page " + name + " " + page.Handle.ToString("x") + " host " + eh.Handle.ToString("x"));
        return page;
    }

    // what a Delphi container does: only the page in front follows the container's size
    static void Layout(int width)
    {
        dock.SetBounds(DX + DW - width, 2, width, DH);
        var front = pageA.Visible ? pageA : pageB;
        front.SetBounds(0, 0, width, DH);
    }

    // Hides a window the way a program does that wants no repaint from it: the visible bit is
    // taken out of its style, without ShowWindow. The driver sees the same style change as for
    // WM_SETREDRAW FALSE.
    static bool styleHidden;
    static void StyleHide(WinForms.Control c)
    {
        SetWindowLongW(c.Handle, -16, GetWindowLongW(c.Handle, -16) & ~0x10000000);
        styleHidden = true;
    }

    // Components in front, the dock made narrower with it (Properties stays hidden at its old
    // width), then the given way back to Properties
    static void ToB(Action back)
    {
        pageB.Visible = true; pageA.Visible = false; pageB.BringToFront(); pageB.SetBounds(0, 0, dock.Width, DH);
        After(900, () => { Layout(380); After(900, back); });
    }

    static void Pause(WinForms.Control c, bool on) { SendMessage(c.Handle, WM_SETREDRAW, (IntPtr)(on ? 0 : 1), IntPtr.Zero); }
    static void Invalidate(WinForms.Control c) { RedrawWindow(c.Handle, IntPtr.Zero, IntPtr.Zero, 0x1 | 0x4 | 0x80 | 0x400); }

    static void Reset()
    {
        pageA.Visible = true; pageB.Visible = false; pageA.BringToFront();
        Layout(DW);
    }

    static Dictionary<string, Action> steps = new Dictionary<string, Action>();
    static List<string> order = new List<string>();
    static void Step(string name, Action a) { steps[name] = a; order.Add(name); }

    [STAThread]
    static int Main(string[] args)
    {
        var want = new List<string>(); bool bFirst = false;
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "b-first") bFirst = true;
            else if (args[i] == "b-software") bSoftware = true;
            else if (args[i] == "settle" && i + 1 < args.Length) settle = int.Parse(args[++i]);
            else want.Add(args[i]);
        }

        form = new ProbeForm { Text = "WPF panels probe", FormBorderStyle = WinForms.FormBorderStyle.None,
                               StartPosition = WinForms.FormStartPosition.Manual, Left = 60, Top = 60, Width = 1000, Height = 600,
                               BackColor = System.Drawing.Color.Magenta, ShowInTaskbar = false };
        dock = new WinForms.Panel { Left = DX, Top = 2, Width = DW, Height = DH, BackColor = System.Drawing.Color.FromArgb(40, 40, 40) };
        form.Controls.Add(dock);
        form.Show();
        if (bFirst) { pageB = MakePage("components", Colors.Red, out boxB); pageA = MakePage("properties", Color.FromRgb(0, 200, 0), out boxA); }
        else { pageA = MakePage("properties", Color.FromRgb(0, 200, 0), out boxA); pageB = MakePage("components", Colors.Red, out boxB); }

        // the tab switch every step starts from: Components was in front, then Properties
        Step("switch", () => { });
        Step("resize", () => { Layout(380); });
        Step("resize-twice", () => { Layout(380); Layout(440); });
        // a program that moves a paused window has to repaint its parent afterwards, on Windows too
        Step("resize-paused", () => { Pause(dock, true); Layout(380); Pause(dock, false); Invalidate(form); });
        Step("resize-paused-wider", () => { Layout(380); Pause(dock, true); Layout(DW); Pause(dock, false); Invalidate(form); });
        Step("resize-paused-page", () => { Pause(pageA, true); Layout(380); Pause(pageA, false); Invalidate(pageA); });
        Step("paused-only", () => { Pause(dock, true); Pause(dock, false); Invalidate(dock); });
        // candidates for what shows the hidden page: its window made visible behind the page in
        // front (WM_SETREDRAW TRUE does that to a hidden window, on Windows too), resized or
        // redrawn while hidden
        Step("hidden-redraw-on", () => { Pause(pageB, false); Layout(380); });
        Step("hidden-redraw-cycle", () => { Pause(pageB, true); Pause(pageB, false); Layout(380); });
        Step("all-paused", () => { Pause(pageA, true); Pause(pageB, true); Layout(380); Pause(pageA, false); Pause(pageB, false); Invalidate(form); });
        Step("hidden-resized", () => { Layout(380); pageB.SetBounds(0, 0, 380, DH); });
        Step("hidden-changed", () => { boxB.Background = Brushes.Blue; boxB.Width = 90; Layout(380); });
        Step("hidden-invalidated", () => { Layout(380); Invalidate(pageB); });
        Step("hidden-shown-hidden", () => { Layout(380); ShowWindow(pageB.Handle, 8); ShowWindow(pageB.Handle, 0); });
        Step("resize-then-update", () => { Layout(380); After(700, () => { boxA.Background = Brushes.Yellow; boxA.Width = 80; }); });
        // The dock is resized while the other tab is in front, then Properties is brought back:
        // its page was hidden, kept its old width, and gets its new one only now (seen in Altium
        // Designer: the panel then showed the tab that was in front before, for good). The order
        // of show, resize and hide is not known, so each is tried. Use "settle 5000" or more.
        Step("switch-resized", () => { ToB(() => { pageA.Visible = true; pageA.BringToFront(); pageA.SetBounds(0, 0, 380, DH); pageB.Visible = false; }); });
        Step("switch-resized-first", () => { ToB(() => { pageA.SetBounds(0, 0, 380, DH); pageA.Visible = true; pageA.BringToFront(); pageB.Visible = false; }); });
        Step("switch-resized-hide-first", () => { ToB(() => { pageB.Visible = false; pageA.Visible = true; pageA.BringToFront(); pageA.SetBounds(0, 0, 380, DH); }); });
        Step("switch-resized-paused", () => { ToB(() => { Pause(dock, true); pageA.Visible = true; pageA.BringToFront(); pageA.SetBounds(0, 0, 380, DH); pageB.Visible = false; Pause(dock, false); Invalidate(form); }); });
        // the page that goes is hidden through its style; the program then repaints the dock
        Step("switch-style-hide", () => { ToB(() => { pageA.Visible = true; pageA.BringToFront(); pageA.SetBounds(0, 0, 380, DH); StyleHide(pageB); Invalidate(dock); }); });
        Step("switch-style-hide-same-size", () => { pageB.Visible = true; pageA.Visible = false; pageB.BringToFront(); pageB.SetBounds(0, 0, dock.Width, DH);
                                                    After(900, () => { pageA.Visible = true; pageA.BringToFront(); StyleHide(pageB); Invalidate(dock); }); });
        // the page that goes has its drawing paused and is then hidden: ShowWindow does nothing
        // to a window without the visible bit, so nobody is told, and the pause never ends
        Step("switch-paused-hide", () => { ToB(() => { Pause(pageB, true); pageA.Visible = true; pageA.BringToFront(); pageA.SetBounds(0, 0, 380, DH); pageB.Visible = false; }); });
        Step("switch-paused-hide-same-size", () => { pageB.Visible = true; pageA.Visible = false; pageB.BringToFront(); pageB.SetBounds(0, 0, dock.Width, DH);
                                                     After(900, () => { Pause(pageB, true); pageA.Visible = true; pageA.BringToFront(); pageB.Visible = false; }); });
        Step("switch-resized-late", () => { ToB(() => { pageA.Visible = true; pageA.BringToFront(); pageB.Visible = false; After(300, () => pageA.SetBounds(0, 0, 380, DH)); }); });
        // The dock is moved and keeps its size, after its page was drawn, and the page then
        // changes a small part of itself. Altium Designer does this when a panel is docked
        // again (pinned): the panel was left black and white, with one fragment drawn.
        Step("moved", () => { dock.Left = DX + 300; After(500, () => { dock.Left = DX; }); });
        Step("moved-then-update", () => { dock.Left = DX + 300; After(500, () => { dock.Left = DX;
                                          After(400, () => { boxA.Background = Brushes.Yellow; boxA.Width = 80; }); }); });

        var todo = want.Count > 0 ? want : order;
        int index = -1;
        Action next = null;
        next = () =>
        {
            index++;
            if (index >= todo.Count) { Log("done"); WinForms.Application.Exit(); return; }
            string name = todo[index];
            if (!steps.ContainsKey(name)) { Log("unknown step " + name); next(); return; }
            // start: Components in front and drawn, then Properties in front and drawn
            form.Width = 1000;
            if (styleHidden) { SetWindowLongW(pageB.Handle, -16, GetWindowLongW(pageB.Handle, -16) | 0x10000000); styleHidden = false; }
            pageB.Visible = true; pageA.Visible = false; pageB.BringToFront(); Layout(DW);
            boxA.Background = Brushes.White; boxA.Width = 60;
            After(900, () =>
            {
                Reset();
                After(900, () =>
                {
                    steps[name]();
                    After(settle, () =>
                    {
                        Log("STATE " + name + " properties " + (IsWindowVisible(pageA.Handle) ? "shown" : "hidden") + " " + pageA.Width +
                            ", components " + (IsWindowVisible(pageB.Handle) ? "shown" : "hidden") + " " + pageB.Width +
                            ((GetWindowLongW(pageB.Handle, -16) & 0x10000000) != 0 ? " WS_VISIBLE" : ""));
                        Log("UNDER " + name + " " + Under());
                        // put right what a step may have left: the hidden page's window visible
                        if (!pageB.Visible) ShowWindow(pageB.Handle, 0);
                        Log("SHOT " + name);
                        After(1100, next);
                    });
                });
            });
        };
        form.Shown += (o, e) => { };
        After(500, () => { Log("ready"); next(); });
        WinForms.Application.Run();
        return 0;
    }

    [DllImport("user32.dll")] static extern IntPtr GetDCEx(IntPtr h, IntPtr rgn, uint flags);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr h, IntPtr dc);
    [DllImport("gdi32.dll")] static extern uint GetPixel(IntPtr dc, int x, int y);

    // what Wine's own window pixels hold where the panel is (the OpenGL view is drawn over
    // them): shares of the page colours over a grid
    static string Under()
    {
        IntPtr dc = GetDCEx(form.Handle, IntPtr.Zero, 2 /* DCX_CACHE */);
        int green = 0, red = 0, black = 0, grey = 0, other = 0, n = 0;
        for (int y = 12; y < DH; y += 24)
            for (int x = dock.Left + 8; x < dock.Right - 4; x += 16)
            {
                uint c = GetPixel(dc, x, y); int r = (int)(c & 255), g = (int)((c >> 8) & 255), b = (int)((c >> 16) & 255); n++;
                if (g > 150 && r < 90 && b < 90) green++;
                else if (r > 180 && g < 80 && b < 80) red++;
                else if (r < 25 && g < 25 && b < 25) black++;
                else if (r == g && g == b) grey++;
                else other++;
            }
        ReleaseDC(form.Handle, dc);
        return "green=" + green * 100 / n + "% red=" + red * 100 / n + "% black=" + black * 100 / n + "% grey=" + grey * 100 / n + "% other=" + other * 100 / n + "%";
    }

    static void After(int ms, Action a)
    {
        var t = new WinForms.Timer { Interval = ms };
        t.Tick += (o, e) => { t.Stop(); t.Dispose(); a(); };
        t.Start();
    }
}
