# Signature Required — music sources

All five tracks are licensed **Creative Commons Attribution 4.0 International (CC BY 4.0)**. They
are free to use commercially, edit, loop and distribute inside the game as long as the attribution
and license notices in [`CREDITS.md`](../../../../../CREDITS.md) are kept. Original MP3 downloads
live beside the OGG files so the licences and source files survive link rot. The `.ogg` files are
what the game imports (Vorbis, quality 6, 44.1 kHz stereo).

| Game asset | Source track | Artist | Source | Changes for the game |
| --- | --- | --- | --- | --- |
| `SW_Music_Runner2088.ogg` | `runner2088.mp3` | wekont | <https://freemusicarchive.org/music/wekont/single/runner2088mp3/> | none (1:37) |
| `SW_Music_TheChase.ogg` | `The Chase` | Hotham | <https://freemusicarchive.org/music/hotham/single/the-chase-1/> | trimmed the 3.4 s silent tail, faded the last 0.4 s for looping (3:37) |
| `SW_Music_HappyTrails.ogg` | `Happy Trails` | Purrple Cat | <https://freemusicarchive.org/music/purrple-cat/oasis/happy-trails/> | trimmed 0.4 s lead-in / 0.6 s tail silence, faded for looping (2:19) |
| `SW_Music_TropicalDream.ogg` | `Tropical Dream` | Surf House Productions | <https://www.free-stock-music.com/surf-house-productions-tropical-dream.html> | trimmed 0.5 s silent tail, faded the last 0.35 s (4:14.55) |
| `SW_Music_SunnyHolidays.ogg` | `Sunny Holidays` | Surf House Productions | <https://www.free-stock-music.com/surf-house-productions-sunny-holidays.html> | trimmed 0.25 s silent tail, faded the last 0.35 s (4:04.90) |

## Kygo-style additions

- **Tropical Dream** — Surf House Productions — 110 BPM tropical chill house, bright bells /
  uplifting EDM beat, 4:15, CC BY 4.0, 100% human-made per free-stock-music.com.
- **Sunny Holidays** — Surf House Productions — 115 BPM tropical house with marimba, xylophone and
  glockenspiel over an EDM beat, 4:05, CC BY 4.0, 100% human-made per free-stock-music.com.
- Surf House Productions' requested credit text:
  `Tropical Dream by Surf House Productions | https://surf-house-productions.bandcamp.com` /
  `Sunny Holidays by Surf House Productions | https://surf-house-productions.bandcamp.com`, plus
  `Royalty Free Music by https://www.free-stock-music.com`. The site's direct MP3 URLs require the
  matching track page as `Referer` (otherwise Apache redirects to the homepage).

Loudness measured on the sources: Runner −15.3 LUFS, The Chase −14.0, Happy Trails −14.4,
Tropical Dream −10.3, Sunny Holidays −10.2. The runtime applies per-track trims
(`SignatureGameMode.cpp`) so all five sit at the same perceived level under the music master.
