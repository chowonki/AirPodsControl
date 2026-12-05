namespace AirPodsControl.Core;

public enum EarAction { None, Pause, Resume }

/// <summary>
/// 착용 개수 변화로 일시정지/다시 재생을 판단한다.
/// 광고는 좌·우 유닛이 번갈아 보내 값이 순간적으로 튈 수 있어, 같은 값이 두 번 연속 와야 받아들인다.
/// </summary>
public sealed class EarLogic
{
    int? _stable;
    int? _candidate;
    int _candidateHits;
    bool _pausedByUs;
    int _countBeforePause;

    public void Reset()
    {
        _stable = null;
        _candidate = null;
        _candidateHits = 0;
        _pausedByUs = false;
    }

    public EarAction Update(int wornCount)
    {
        if (_stable is null)
        {
            _stable = wornCount;
            return EarAction.None;
        }

        if (wornCount == _stable)
        {
            _candidate = null;
            return EarAction.None;
        }

        if (_candidate == wornCount)
        {
            _candidateHits++;
        }
        else
        {
            _candidate = wornCount;
            _candidateHits = 1;
        }

        if (_candidateHits < 2)
            return EarAction.None;

        int previous = _stable.Value;
        _stable = wornCount;
        _candidate = null;

        if (wornCount < previous)
        {
            if (!_pausedByUs)
            {
                _pausedByUs = true;
                _countBeforePause = previous;
            }
            return EarAction.Pause;
        }

        // 뺐던 만큼 다시 꼈을 때만, 그리고 우리가 멈춘 경우에만 다시 재생한다.
        if (_pausedByUs && wornCount >= _countBeforePause)
        {
            _pausedByUs = false;
            return EarAction.Resume;
        }

        return EarAction.None;
    }
}
