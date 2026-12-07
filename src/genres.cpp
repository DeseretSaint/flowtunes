#include "genres.h"

#include <QRandomGenerator>

namespace Genres {

const QList<Genre> &all() {
    static const QList<Genre> genres{
        {"lofi", "Lo-fi", "lo-fi hip hop, mellow, dusty drums, warm bass, relaxed and nostalgic",
         "lo-fi hip hop song, soft laid-back vocals, mellow sung hooks, dusty drums, warm keys",
         {"jazzy Rhodes piano chords", "soft vinyl crackle", "muted guitar licks", "rainy evening mood", "tape-warped piano melody",
          "sleepy saxophone phrases", "slow head-nodding swing", "gentle vibraphone", "late night study session"},
         {"Dusty", "Sleepy", "Rainy", "Faded", "Mellow", "Hazy", "Quiet", "Lazy", "Cozy", "Worn"},
         {"Notebook", "Window", "Cassette", "Sunday", "Balcony", "Streetlight", "Teacup", "Library", "Bus Stop", "Sweater"}},
        {"ambient", "Ambient", "ambient, slow evolving pads, spacious reverb, calm and weightless, no drums",
         "ambient dream pop song, ethereal airy vocals, slow sung melody, spacious pads",
         {"soft piano notes drifting in", "deep sub drone", "shimmering glassy textures", "distant choir-like synths", "warm analog tape hiss",
          "gentle field recordings of wind", "slow swelling strings", "granular sparkles", "wide oceanic atmosphere"},
         {"Drifting", "Weightless", "Pale", "Distant", "Still", "Endless", "Silver", "Slow", "Hollow", "Soft"},
         {"Horizon", "Tide", "Fog", "Glacier", "Orbit", "Meadow", "Echo", "Snowfall", "Lantern", "Cloud"}},
        {"synthwave", "Synthwave", "synthwave, retro 80s analog synths, driving bassline, gated reverb drums, neon night drive",
         "synthwave pop song, 80s style lead vocals, catchy sung chorus, analog synths",
         {"soaring lead synth melody", "arpeggiated sequences", "dreamy pads", "punchy tom fills", "outrun energy", "melancholic chords",
          "bright polysynth stabs", "slow cruising tempo", "cinematic intro"},
         {"Neon", "Chrome", "Midnight", "Electric", "Velvet", "Burning", "Endless", "Laser", "Crimson", "Lost"},
         {"Boulevard", "Skyline", "Highway", "Arcade", "Sunset", "Coastline", "Palm", "Mirage", "Motel", "Overdrive"}},
        {"deephouse", "Deep House", "deep house, four on the floor, warm sub bass, smooth chords, steady groove, hypnotic",
         "deep house song, soulful vocals, smooth sung hook, warm bass, four on the floor",
         {"jazzy electric piano stabs", "shuffling hi-hats", "soulful pad swells", "rolling organ bass", "airy plucks", "late night club mood",
          "sunset rooftop mood", "filtered chord loops", "crisp claps"},
         {"Velvet", "Golden", "Warm", "Late", "Smooth", "Soulful", "Hidden", "Amber", "Slow", "Liquid"},
         {"Rooftop", "Lounge", "Harbor", "Afterglow", "Balcony", "Embrace", "Avenue", "Tide", "Terrace", "Fever"}},
        {"techno", "Techno", "techno, driving four on the floor kick, hypnotic and relentless, dark warehouse energy",
         "techno track with vocals, hypnotic spoken and sung lines, driving kick, dark synths",
         {"acid bassline", "rumbling low end", "metallic percussion", "dubby chord stabs", "rising filter sweeps", "minimal and stripped back",
          "pulsing modular sequences", "industrial textures", "melodic synth arpeggios"},
         {"Concrete", "Iron", "Black", "Static", "Hollow", "Steel", "Cold", "Endless", "Pulse", "Dark"},
         {"Warehouse", "Tunnel", "Engine", "Signal", "Grid", "Machine", "Bunker", "Circuit", "Factory", "Current"}},
        {"dnb", "Drum & Bass", "liquid drum and bass, fast rolling breakbeats, deep sub bass, smooth and uplifting",
         "liquid drum and bass song, soaring female vocals, sung chorus, fast breakbeat, deep sub bass",
         {"lush piano chords", "atmospheric pads", "jazzy Rhodes", "crisp snare rolls", "warm reese bass", "soulful strings",
          "sparkling arpeggios", "dreamy intro", "energetic drop"},
         {"Liquid", "Rolling", "Bright", "Rushing", "Electric", "Weightless", "Golden", "Racing", "Shining", "Open"},
         {"River", "Skyline", "Rain", "Pulse", "Horizon", "Momentum", "Daylight", "Current", "Flight", "Lights"}},
        {"jazz", "Jazz", "smooth jazz, small combo, brushed drums, upright bass, relaxed swing, intimate club",
         "vocal jazz song, smooth crooning singer, swing rhythm, piano trio",
         {"warm piano trio", "mellow tenor saxophone lead", "muted trumpet melody", "clean hollow-body guitar", "walking bassline",
          "late night ballad tempo", "light bossa nova rhythm", "vibraphone solo", "cool modal harmony"},
         {"Blue", "Smoky", "Late", "Velvet", "Mellow", "Cool", "Quiet", "Lonely", "Midnight", "Easy"},
         {"Corner", "Martini", "Alley", "Room", "Avenue", "Hour", "Lounge", "Rain", "Waltz", "Cigarette"}},
        {"classical", "Classical", "classical, expressive and elegant, concert hall acoustics, flowing melody",
         "classical art song, operatic soprano singing, piano accompaniment, expressive and elegant",
         {"solo piano", "string quartet", "gentle cello lead", "baroque counterpoint", "romantic era harmony", "soft woodwinds",
          "minimalist repeating patterns", "harp arpeggios", "chamber orchestra"},
         {"Silent", "Gentle", "Autumn", "Pale", "Graceful", "Distant", "Tender", "Winter", "Morning", "Old"},
         {"Garden", "Fountain", "Prelude", "Cathedral", "Promenade", "Letter", "River", "Portrait", "Etude", "Ballroom"}},
        {"downtempo", "Downtempo", "downtempo, laid-back electronic groove, deep bass, organic textures, warm and unhurried",
         "trip hop song, smoky intimate vocals, sung verses, laid-back groove, deep bass",
         {"trip hop drum break", "dubby echoes", "sitar-like plucks", "smoky electric piano", "hand percussion", "hazy pads",
          "soft flute melody", "slow rolling bassline", "sunset beach mood"},
         {"Smoky", "Sunlit", "Slow", "Hazy", "Drifting", "Warm", "Low", "Golden", "Faded", "Coastal"},
         {"Bazaar", "Shoreline", "Caravan", "Veranda", "Lagoon", "Dusk", "Courtyard", "Breeze", "Market", "Haze"}},
        {"jpop", "J-Pop", "chill J-pop R&B, mid-tempo 95-105 BPM, night-city groove, minor-key and bittersweet, warm Rhodes electric piano, plucked melodic bass, muted clean electric guitar, crisp soft drums, silky night pads, stylish and emotive",
         "chill J-pop R&B song, breathy expressive Japanese female vocals, catchy bilingual hook with English phrases, warm R&B-tinged minor chords, crisp soft drums, layered chorus harmonies, polished and intimate",
         {"warm Rhodes electric piano chords", "melodic plucked bass groove", "muted clean electric guitar", "crisp snap-snare drums",
          "night-city neon pads", "silky layered chorus harmonies", "gentle vocal chops", "glockenspiel sparkle",
          "smoky late-night keys", "hooky vocal refrain"},
         {"Chill", "Bittersweet", "Dreamy", "Nocturnal", "Velvet", "Smoky", "Gentle", "Golden", "Cool", "Tender"},
         {"Tokyo", "Midnight", "Rooftop", "Nightfall", "Bicycle", "Train", "Skyline", "Rain", "Polaris", "Neon"}, "ja",
         "Write it like a polished chill J-pop R&B song from a stylish late-night Japanese playlist: cool, bittersweet, nocturnal and intimate, in a minor key. Japanese lyrics with English woven in — the hook and usually the title are a short English phrase that repeats, like 'Night Walker' or 'My Polaris'. Pick one concrete image world and stay inside it: cigarette smoke and neon, candlelight, rain on glass, a red scarf, moonlight and constellations, an empty classroom, a phone screen at midnight. Address one 'kimi' from start to finish. Keep lines short and singable, ending on open vowels. Build the hook from two to four words that repeat and answer each other, with a call-and-response feel and soft 'ooh' and 'ah' harmonies under the chorus. Tell one small story — a pinky promise, a last cigarette, a message never sent — not vague mood words. Structure: a short ad-libbed intro, verse, pre-chorus lift, chorus carrying the English catchphrase, verse two, chorus, bridge, final chorus. The title is one to three words, usually the English catchphrase itself."},
        {"postrock", "Post-Rock", "post-rock, clean delayed electric guitars, slow build, wide and cinematic, emotional",
         "post-rock song with vocals, emotional sung verses, delayed guitars, slow build",
         {"tremolo-picked guitar crescendo", "soft piano opening", "swelling strings", "steady driving drums", "shimmering reverb",
          "quiet reflective passage", "soaring climax", "warm bass guitar", "glockenspiel accents"},
         {"Burning", "Quiet", "Broken", "Endless", "Rising", "Hollow", "Distant", "Last", "Fading", "Open"},
         {"Lighthouse", "Valley", "Bridge", "Signal", "Sky", "Field", "Winter", "Ocean", "Summit", "Coast"}},
        {"acoustic", "Acoustic", "acoustic, fingerstyle guitar, warm and intimate, natural room sound, gentle and bright",
         "acoustic folk song, warm singer-songwriter vocals, strummed acoustic guitar, intimate",
         {"folk picking patterns", "soft upright bass", "light hand percussion", "mandolin accents", "open tuning harmonics",
          "slow campfire mood", "sunny morning mood", "nylon string guitar", "gentle piano accompaniment"},
         {"Sunny", "Little", "Simple", "Golden", "Wooden", "Lazy", "Early", "Gentle", "Homeward", "Wild"},
         {"Porch", "Orchard", "Road", "Kitchen", "River", "Morning", "Cabin", "Harvest", "Meadow", "Trail"}},
        {"cinematic", "Cinematic", "cinematic orchestral score, sweeping and atmospheric, slow building, epic yet calm",
         "cinematic orchestral song, powerful soaring vocals, choir, sweeping strings, epic",
         {"soaring strings", "deep brass swells", "delicate piano motif", "pulsing ostinato", "ethereal pads", "distant taiko drums",
          "hopeful major key", "mysterious minor key", "wide open landscape mood"},
         {"Rising", "Silent", "Ancient", "Endless", "Fallen", "Hidden", "Eternal", "Distant", "Shattered", "Northern"},
         {"Kingdom", "Horizon", "Voyage", "Empire", "Frontier", "Citadel", "Ocean", "Legacy", "Expanse", "Dawn"}},
    };
    return genres;
}

QStringList ids() {
    QStringList found;
    for (const Genre &genre : all())
        found << genre.id;
    return found;
}

bool has(const QString &id) { return ids().contains(id); }

QString name(const QString &id) {
    for (const Genre &genre : all())
        if (genre.id == id)
            return genre.name;
    return {};
}

QString language(const QString &id) {
    for (const Genre &genre : all())
        if (genre.id == id)
            return genre.language;
    return {};
}

QString brief(const QString &id) {
    for (const Genre &genre : all())
        if (genre.id == id)
            return genre.brief;
    return {};
}

QString caption(const QString &id, QRandomGenerator &random, bool lyrics) {
    for (const Genre &genre : all()) {
        if (genre.id != id)
            continue;
        const int first = random.bounded(genre.turns.size());
        // Any turn but the first one again.
        const int second = (first + 1 + random.bounded(genre.turns.size() - 1)) % genre.turns.size();
        if (lyrics)
            return QString("%1, %2, %3").arg(genre.song, genre.turns[first], genre.turns[second]);
        return QString("%1, %2, %3, instrumental").arg(genre.sound, genre.turns[first], genre.turns[second]);
    }
    return {};
}

QString title(const QString &id, QRandomGenerator &random) {
    for (const Genre &genre : all())
        if (genre.id == id)
            return genre.moods[random.bounded(genre.moods.size())] + " " + genre.things[random.bounded(genre.things.size())];
    return {};
}

} // namespace Genres
