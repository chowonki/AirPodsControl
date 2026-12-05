using Windows.Media.Control;

namespace AirPodsControl.Services;

/// <summary>
/// 윈도우 미디어 세션(스포티파이, 브라우저 영상 등)을 멈추고 다시 재생한다.
/// 재생/정지 토글 키를 누르는 방식이 아니라 "재생 중인 것만 멈추고, 우리가 멈춘 것만 다시 재생"하므로
/// 멈춰 있던 영상이 엉뚱하게 재생되는 일이 없다.
/// </summary>
public sealed class MediaControl
{
    readonly HashSet<string> _pausedByUs = new();
    readonly SemaphoreSlim _gate = new(1, 1);
    GlobalSystemMediaTransportControlsSessionManager? _manager;

    public async Task PauseAsync()
    {
        await _gate.WaitAsync();
        try
        {
            _manager ??= await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
            foreach (var session in _manager.GetSessions())
            {
                if (session.GetPlaybackInfo()?.PlaybackStatus != GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing)
                    continue;
                if (await session.TryPauseAsync())
                    _pausedByUs.Add(session.SourceAppUserModelId);
            }
        }
        catch
        {
        }
        finally
        {
            _gate.Release();
        }
    }

    public async Task ResumeAsync()
    {
        await _gate.WaitAsync();
        try
        {
            _manager ??= await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
            foreach (var session in _manager.GetSessions())
            {
                if (!_pausedByUs.Contains(session.SourceAppUserModelId))
                    continue;
                if (session.GetPlaybackInfo()?.PlaybackStatus == GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused)
                    await session.TryPlayAsync();
            }
        }
        catch
        {
        }
        finally
        {
            _pausedByUs.Clear();
            _gate.Release();
        }
    }
}
