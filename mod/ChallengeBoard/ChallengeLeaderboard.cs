using System;
using System.Threading.Tasks;
using ChallengeBoard.UI;
using HMUI;
using LeaderboardCore.Interfaces;
using LeaderboardCore.Managers;
using LeaderboardCore.Models;
using Zenject;

namespace ChallengeBoard
{
    /// <summary>Adds the board to the leaderboard switcher, after BeatLeader and ScoreSaber.</summary>
    internal class ChallengeLeaderboard : CustomLeaderboard, IInitializable, IDisposable, INotifyLeaderboardSet
    {
        private readonly CustomLeaderboardManager _manager;
        private readonly BoardView _board;
        private readonly PanelView _panel;
        private readonly Session _session;
        private bool _gone;

        public ChallengeLeaderboard(CustomLeaderboardManager manager, BoardView board, PanelView panel, Session session)
        {
            _manager = manager;
            _board = board;
            _panel = panel;
            _session = session;
        }

        protected override ViewController panelViewController => _panel;
        protected override ViewController leaderboardViewController => _board;

        public void Initialize()
        {
            _board.MapLoaded += _panel.ShowMap;
            _ = _session.Start();
            Join();
        }

        /// <summary>The switcher lists boards in the order they join, so let every other mod go first.</summary>
        private async void Join()
        {
            await Task.Delay(300);
            if (!_gone) _manager.Register(this);
        }

        public void Dispose()
        {
            _gone = true;
            _board.MapLoaded -= _panel.ShowMap;
            _manager.Unregister(this);
        }

        public void OnLeaderboardSet(BeatmapKey beatmapKey)
        {
            _ = _session.Refresh();
            _board.SetMap(beatmapKey);
        }
    }
}
