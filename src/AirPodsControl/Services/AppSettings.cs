using System.IO;
using System.Text.Json;
using Microsoft.Win32;

namespace AirPodsControl.Services;

public sealed class AppSettings
{
    /// <summary>이어폰을 빼면 재생을 멈춘다.</summary>
    public bool AutoPause { get; set; } = true;

    /// <summary>다시 끼면 이어서 재생한다.</summary>
    public bool AutoResume { get; set; } = true;

    /// <summary>AirPods가 이 PC에 연결돼 있을 때만 자동 일시정지를 한다.</summary>
    public bool OnlyWhenConnected { get; set; } = true;

    /// <summary>배터리가 20% 이하로 내려가면 알린다.</summary>
    public bool LowBatteryAlert { get; set; } = true;

    /// <summary>Ctrl+Alt+N으로 노이즈 제어 모드를 순환한다.</summary>
    public bool Hotkey { get; set; } = true;

    public int RssiThreshold { get; set; } = -75;

    static readonly JsonSerializerOptions Options = new() { WriteIndented = true };

    static string FilePath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "AirPodsControl", "settings.json");

    public static AppSettings Load()
    {
        try
        {
            if (File.Exists(FilePath))
                return JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(FilePath)) ?? new AppSettings();
        }
        catch
        {
        }
        return new AppSettings();
    }

    public void Save()
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(FilePath)!);
            File.WriteAllText(FilePath, JsonSerializer.Serialize(this, Options));
        }
        catch
        {
        }
    }
}

/// <summary>윈도우 시작 시 자동 실행(현재 사용자 Run 키).</summary>
public static class AutoStart
{
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string ValueName = "AirPodsControl";

    public static bool Enabled
    {
        get
        {
            try
            {
                using var key = Registry.CurrentUser.OpenSubKey(RunKey);
                return key?.GetValue(ValueName) is string;
            }
            catch
            {
                return false;
            }
        }
        set
        {
            try
            {
                using var key = Registry.CurrentUser.CreateSubKey(RunKey);
                if (value && Environment.ProcessPath is { } path)
                    key.SetValue(ValueName, $"\"{path}\"");
                else
                    key.DeleteValue(ValueName, throwOnMissingValue: false);
            }
            catch
            {
            }
        }
    }
}
