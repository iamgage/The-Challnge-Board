"""Downloads the BeatMods releases that ChallengeBoard compiles against."""
import io, json, sys, urllib.request, zipfile

game, out = sys.argv[1], sys.argv[2]
want = {'BSIPA', 'BeatSaberMarkupLanguage', 'SiraUtil', 'SongCore', 'LeaderboardCore'}

def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'ChallengeBoard-CI'}), timeout=120).read()

mods = json.loads(get(f'https://beatmods.com/api/mods?gameName=BeatSaber&gameVersion={game}&status=verified'))['mods']
for m in mods:
    if m['mod']['name'] in want:
        v = m['latest']
        print(m['mod']['name'], v['modVersion'])
        z = zipfile.ZipFile(io.BytesIO(get(f"https://beatmods.com/cdn/mod/{v['zipHash']}.zip")))
        z.extractall(out)
        # BSIPA ships its loader under IPA/, the game sees it in Managed
        for n in z.namelist():
            if n.startswith('IPA/Data/Managed/') and n.endswith('.dll'):
                open(f"{out}/Beat Saber_Data/Managed/{n.rsplit('/', 1)[1]}", 'wb').write(z.read(n))
        want.discard(m['mod']['name'])
if want:
    sys.exit(f'Not on BeatMods for {game}: {", ".join(sorted(want))}')
