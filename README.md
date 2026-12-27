# The Challenge Board

A Beat Saber leaderboard for challenge maps, ranked by guild level. Works with [Challenge Saber](https://dev.guildsaber.com/guilds/1), [BSCC](https://dev.guildsaber.com/guilds/2), Tech Saber and Rank Saber.

**Website:** https://challenge-board.gagecorduckstreams.workers.dev

- `mod/` is the PC mod (Beat Saber 1.40.8). It adds a board after BeatLeader and ScoreSaber, coloured to match your level, with profile pictures, level badges, score details, player rankings and a "What to pass" tab that can download a map and take you straight to it, skip the ones you can't pass, and find more. The Playlists tab saves any level's playlist, or only the maps you haven't passed (PlaylistManager shows them in game).
  For Challenge Saber and BSCC it finds you, reads your level and gets playlists with [GuildSaber's own client](https://github.com/GuildSaber/GuildSaber) by Kuurama, and falls back to the website if that doesn't answer. The mod is licensed under the AGPL-3.0, see `mod/LICENSE` and `mod/NOTICE.md`.
- `quest/` is the standalone Quest mod (Beat Saber 1.40.8), with the same board, players, What to pass, playlists and guilds. New, so expect bugs. See `quest/NOTICE.md` for the licence.
- `website/` is the Cloudflare Worker behind both the site and the mod.

## Install the mod

1. Install BSIPA, SiraUtil, BeatSaberMarkupLanguage, SongCore and LeaderboardCore with your mod manager.
2. Download the zip from [Releases](https://github.com/iamgage/The-Challnge-Board/releases) and extract it into your Beat Saber folder.
3. Pick a map and use the arrows beside the leaderboard to switch to The Challenge Board.

There is nothing to sign in to in the game: the mod finds you by the Steam or Meta account you play on.

Scores come from the BeatLeader and ScoreSaber mods through GuildSaber, so keep one of those installed.

## Install on Quest

1. Mod Beat Saber 1.40.8 with ModsBeforeFriday or another Scotland2 patcher, and install the BeatLeader mod.
2. Download the `.qmod` from [Releases](https://github.com/iamgage/The-Challnge-Board/releases) and upload it there. It installs what it needs by itself.
3. In Solo, press the big arrow on the right of the leaderboard to switch to The Challenge Board, and again to go back.

It finds you by the BeatLeader mod or your Meta account. If it can't, press **Account** and paste your BeatLeader or ScoreSaber profile link.

## Turn on BeatLeader sign-in for the website

1. Create an app in the BeatLeader developer portal with this callback URL:
   `https://challenge-board.gagecorduckstreams.workers.dev/auth/callback`
2. In Cloudflare, open the `challenge-board` Worker, then Settings, then Variables and Secrets.
3. Add two secrets: `BL_CLIENT_ID` and `BL_CLIENT_SECRET`.

Never put the client secret in this repo.

## Deploy the website

    cd website
    npx wrangler deploy
