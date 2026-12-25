using System;
using ChallengeBoard.UI;
using HMUI;
using LeaderboardCore.Interfaces;
using LeaderboardCore.Managers;
using LeaderboardCore.Models;
using Zenject;

namespace ChallengeBoard
{
    /// <summary>Adds the board to the leaderboard switcher, beside BeatLeader and ScoreSaber.</summary>
    internal class ChallengeLeaderboard : CustomLeaderboard, IInitializable, IDisposable, INotifyLeaderboardSet
    {
        private readonly CustomLeaderboardManager _manager;
        private readonly BoardView _board;
        private readonly PanelView _panel;
        private readonly Session _session;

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
            _manager.Register(this);
            _board.MapLoaded += _panel.ShowMap;
            _ = _session.Refresh();
        }

        public void Dispose()
        {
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
