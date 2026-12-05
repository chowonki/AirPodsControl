using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Runtime.InteropServices;
using AirPodsControl.Core;
using WinForms = System.Windows.Forms;

namespace AirPodsControl.UI;

/// <summary>작업 표시줄 트레이 아이콘. 양쪽 중 낮은 배터리를 숫자로 그려 보여 준다.</summary>
public sealed class TrayIcon : IDisposable
{
    readonly WinForms.NotifyIcon _icon;
    readonly WinForms.ToolStripMenuItem[] _modeItems;
    readonly WinForms.ToolStripSeparator _modeSeparator;
    Icon? _current;
    string _drawnKey = "";

    public event Action? Clicked;
    public event Action<NoiseMode>? ModeRequested;
    public event Action? ExitRequested;

    public TrayIcon()
    {
        var menu = new WinForms.ContextMenuStrip();
        menu.Items.Add("열기", null, (_, _) => Clicked?.Invoke());
        menu.Items.Add(new WinForms.ToolStripSeparator());

        _modeItems =
        [
            ModeItem("끔", NoiseMode.Off),
            ModeItem("노이즈 캔슬링", NoiseMode.NoiseCancellation),
            ModeItem("주변음 허용", NoiseMode.Transparency),
            ModeItem("적응형", NoiseMode.Adaptive),
        ];
        menu.Items.AddRange(_modeItems);
        _modeSeparator = new WinForms.ToolStripSeparator();
        menu.Items.Add(_modeSeparator);
        menu.Items.Add("종료", null, (_, _) => ExitRequested?.Invoke());

        _icon = new WinForms.NotifyIcon
        {
            Text = "AirPods Control",
            ContextMenuStrip = menu,
            Visible = true,
        };
        _icon.MouseClick += (_, e) =>
        {
            if (e.Button == WinForms.MouseButtons.Left)
                Clicked?.Invoke();
        };

        Draw(null, false);
    }

    WinForms.ToolStripMenuItem ModeItem(string text, NoiseMode mode)
    {
        var item = new WinForms.ToolStripMenuItem(text) { Tag = mode };
        item.Click += (_, _) => ModeRequested?.Invoke(mode);
        return item;
    }

    public void Update(ViewState v)
    {
        int? lowest = (v.Left, v.Right) switch
        {
            (int l, int r) => Math.Min(l, r),
            (int l, null) => l,
            (null, int r) => r,
            _ => null,
        };
        Draw(v.HasData ? lowest : null, v.Stale);

        string tip = !v.HasData
            ? "AirPods Control — 찾는 중"
            : v.Headphones
                ? $"{v.Title}\n배터리 {Percent(v.Left)}"
                : $"{v.Title}\n왼쪽 {Percent(v.Left)} · 오른쪽 {Percent(v.Right)} · 케이스 {Percent(v.Case)}";
        // 트레이 도움말은 길이 제한이 있다.
        _icon.Text = tip.Length > 120 ? tip[..120] : tip;

        bool canControl = v.ControlConnected && v.Support != NoiseSupport.None;
        foreach (var item in _modeItems)
        {
            var mode = (NoiseMode)item.Tag!;
            item.Visible = canControl && (mode != NoiseMode.Adaptive || v.Support == NoiseSupport.Adaptive);
            item.Checked = v.Mode == mode;
        }
        _modeSeparator.Visible = canControl;
    }

    static string Percent(int? value) => value is int p ? $"{p}%" : "–";

    public void Notify(string title, string text) =>
        _icon.ShowBalloonTip(5000, title, text, WinForms.ToolTipIcon.Info);

    void Draw(int? percent, bool stale)
    {
        string key = $"{percent}|{stale}";
        if (key == _drawnKey)
            return;
        _drawnKey = key;

        using var bitmap = new Bitmap(32, 32);
        using (var g = Graphics.FromImage(bitmap))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.Clear(Color.Transparent);

            // 밝은/어두운 작업 표시줄 어디서나 읽히도록 어두운 바탕을 직접 그린다.
            using var back = new SolidBrush(Color.FromArgb(stale ? 150 : 235, 28, 28, 30));
            using var path = RoundedRect(new RectangleF(0, 3, 32, 26), 8);
            g.FillPath(back, path);

            string text = percent is int p ? (p >= 100 ? "100" : p.ToString()) : "–";
            var color = percent is <= 20 ? Color.FromArgb(255, 69, 58) : Color.White;
            if (stale)
                color = Color.FromArgb(170, color);

            float size = text.Length >= 3 ? 12f : 17f;
            using var font = new Font("Segoe UI", size, FontStyle.Bold, GraphicsUnit.Pixel);
            using var brush = new SolidBrush(color);
            using var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
            g.DrawString(text, font, brush, new RectangleF(0, 3, 32, 26), format);
        }

        IntPtr handle = bitmap.GetHicon();
        try
        {
            using var temp = Icon.FromHandle(handle);
            var icon = (Icon)temp.Clone();
            _icon.Icon = icon;
            _current?.Dispose();
            _current = icon;
        }
        finally
        {
            DestroyIcon(handle);
        }
    }

    static GraphicsPath RoundedRect(RectangleF r, float radius)
    {
        float d = radius * 2;
        var path = new GraphicsPath();
        path.AddArc(r.X, r.Y, d, d, 180, 90);
        path.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        path.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }

    public void Dispose()
    {
        _icon.Visible = false;
        _icon.Dispose();
        _current?.Dispose();
    }

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool DestroyIcon(IntPtr handle);
}
