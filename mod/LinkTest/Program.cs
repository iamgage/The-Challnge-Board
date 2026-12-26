using System;
using System.Threading;
using ChallengeBoard;

var direct = new GuildSaberDirect("ChallengeBoardMod-CI/1.0", Console.WriteLine);
var bad = 0;
void Check(string name, string? answer, string expect)
{
    var ok = answer != null && answer.Contains(expect);
    if (!ok) bad++;
    Console.WriteLine($"{(ok ? "ok  " : "FAIL")} {name}: {(answer == null ? "nothing" : answer.Length > 300 ? answer.Substring(0, 300) + "..." : answer)}");
}
var no = CancellationToken.None;
Check("find player", direct.FindPlayer("76561199068365172", no).Result, "\"Id\":151");
Check("stats", direct.Stats(151, 1, no).Result, "\"Lvl\":");
Check("playlist", direct.Playlist(163, 0, no).Result, "\"playlistTitle\":\"CS (General) - Lvl 28\"");
Check("songs", direct.Playlist(163, 0, no).Result, "\"songs\":[{\"hash\":");
Check("sync link", direct.Playlist(163, 0, no).Result, "\"syncURL\":\"https");
Check("unpassed", direct.Playlist(163, 151, no).Result, "\"songs\":[{\"hash\":");
var outside = direct.Stats(151, 2, no).Result;
Console.WriteLine($"not in BSCC: {outside ?? "nothing"}");
if (outside != null && outside.Contains("\"Lvl\":0") == false) bad++;
return bad == 0 ? 0 : 1;
