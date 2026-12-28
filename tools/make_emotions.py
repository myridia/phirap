import sys
import xml.etree.ElementTree as ElementTree

FAVOURITES = [
    ('🙂', 'Smile', 'I am friendly, all is well.', (70, 45, 0)),
    ('😀', 'Happy', 'I am in a very good mood.', (70, 45, 0)),
    ('😄', 'Laughing', 'That is funny!', (70, 45, 0)),
    ('😁', 'Grinning', 'I am pleased, or a little cheeky.', (70, 45, 0)),
    ('😂', 'Tears of joy', 'So funny that I am crying.', (70, 45, 0)),
    ('🤣', 'Rolling with laughter', 'I cannot stop laughing.', (70, 45, 0)),
    ('😊', 'Pleased', 'Thank you, that makes me happy.', (70, 45, 0)),
    ('😇', 'Angel', 'I am good, I did nothing wrong.', (70, 45, 0)),
    ('😉', 'Wink', 'I am only joking, or it is our secret.', (70, 45, 0)),
    ('😍', 'In love', 'I love it, or I love you.', (70, 45, 0)),
    ('😘', 'Kiss', 'A kiss for you.', (70, 45, 0)),
    ('😋', 'Tasty', 'That is delicious.', (70, 45, 0)),
    ('😜', 'Joking', 'I am being silly, do not take it seriously.', (70, 45, 0)),
    ('😎', 'Cool', 'No problem, I am relaxed.', (70, 45, 0)),
    ('🤔', 'Thinking', 'I am not sure, let me think.', (70, 45, 0)),
    ('😐', 'Neutral', 'I have nothing to say about that.', (70, 45, 0)),
    ('😏', 'Smirk', 'I know something, or I am teasing you.', (70, 45, 0)),
    ('🙄', 'Rolling eyes', 'Oh no, not again. I am annoyed.', (70, 45, 0)),
    ('😴', 'Sleeping', 'I am tired, or that is boring.', (70, 45, 0)),
    ('😷', 'Sick', 'I have a cold or feel ill.', (70, 45, 0)),
    ('🤒', 'Fever', 'I have a temperature and need rest.', (70, 45, 0)),
    ('😮', 'Surprised', 'Oh! I did not expect that.', (70, 45, 0)),
    ('😱', 'Shocked', 'That is terrible, or it scares me.', (70, 45, 0)),
    ('😳', 'Embarrassed', 'Oops, that makes me blush.', (70, 45, 0)),
    ('😕', 'Confused', 'I do not understand.', (70, 45, 0)),
    ('🙁', 'Sad', 'That is a pity.', (70, 45, 0)),
    ('😢', 'Crying', 'I am sad, it hurts.', (70, 45, 0)),
    ('😭', 'Crying loudly', 'I am very sad, or very touched.', (70, 45, 0)),
    ('😡', 'Angry', 'I am really angry.', (70, 45, 0)),
    ('😅', 'Relieved', 'Phew, that was close.', (70, 45, 0)),
    ('🤗', 'Hug', 'A hug for you, or welcome.', (70, 45, 0)),
    ('🤝', 'Handshake', 'We have a deal, we agree.', (250, 200, 60)),
    ('👍', 'Thumbs up', 'Good, yes, I agree.', (250, 200, 60)),
    ('👎', 'Thumbs down', 'Bad, no, I do not agree.', (250, 200, 60)),
    ('👌', 'Okay', 'Perfect, all is fine.', (250, 200, 60)),
    ('👋', 'Hello or goodbye', 'I wave to you.', (250, 200, 60)),
    ('👏', 'Applause', 'Well done, bravo!', (250, 200, 60)),
    ('🙏', 'Please or thank you', 'A polite request, or many thanks.', (250, 200, 60)),
    ('💪', 'Strong', 'You can do it, stay strong.', (250, 200, 60)),
    ('✌️', 'Peace', 'Peace, or a victory.', (250, 200, 60)),
    ('❤️', 'Heart', 'I love you, or I like it very much.', (225, 60, 60)),
    ('💔', 'Broken heart', 'I am heartbroken.', (225, 60, 60)),
    ('🌹', 'Rose', 'A flower for you, with love or respect.', (230, 75, 100)),
    ('🎉', 'Party', 'Congratulations, let us celebrate!', (200, 125, 235)),
    ('🎂', 'Birthday cake', 'Happy birthday!', (240, 145, 180)),
    ('🍺', 'Beer', 'Cheers, let us have a drink.', (240, 180, 50)),
    ('☕', 'Coffee', 'Time for a break, or good morning.', (190, 130, 85)),
    ('🔥', 'Fire', 'That is great, or very hot.', (245, 120, 40)),
]

GROUPS = {
    "Smileys & Emotion": (0, (240, 190, 60)),
    "People & Body": (1, (250, 200, 60)),
    "Animals & Nature": (2, (115, 190, 95)),
    "Food & Drink": (3, (240, 150, 60)),
    "Activities": (4, (200, 125, 235)),
    "Travel & Places": (5, (95, 165, 235)),
    "Objects": (6, (150, 170, 190)),
    "Symbols": (7, (95, 165, 235)),
    "Flags": (8, (150, 170, 190)),
}

FACES = {
    "face-smiling", "face-affection", "face-tongue", "face-hand",
    "face-neutral-skeptical", "face-sleepy", "face-unwell", "face-hat",
    "face-glasses", "face-concerned",
}
ANGRY_FACES = {"\U0001F624", "\U0001F621", "\U0001F620", "\U0001F92C"}
NEWEST = 15.0


def read_words(path):
    words = {}
    names = {}
    for item in ElementTree.parse(path).getroot().iter("annotation"):
        key = item.get("cp")
        if item.get("type") == "tts":
            names[key] = item.text.strip()
        else:
            words[key] = [w.strip() for w in item.text.split("|")]
    return words, names


def quote(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main(test_path, english_path, german_path, out_c, out_h):
    english, english_names = read_words(english_path)
    german, german_names = read_words(german_path)
    favourites = {f[0]: f for f in FAVOURITES}
    positions = {}
    lines = []
    group = subgroup = ""

    for line in open(test_path, encoding="utf-8"):
        if line.startswith("# group:"):
            group = line.split(":", 1)[1].strip()
        elif line.startswith("# subgroup:"):
            subgroup = line.split(":", 1)[1].strip()
        if group not in GROUPS or "; fully-qualified" not in line:
            continue
        codes = [int(c, 16) for c in line.split(";")[0].split()]
        version, name = line.split("#", 1)[1].split("E", 1)[1].split(" ", 1)
        name = name.strip()
        if float(version) > NEWEST or 0x200D in codes or 0x20E3 in codes:
            continue
        if any(0x1F3FB <= c <= 0x1F3FF for c in codes):
            continue

        text = "".join(map(chr, codes))
        key = text.replace("\uFE0F", "")
        number, color = GROUPS[group]
        face = subgroup in FACES or text in ANGRY_FACES
        if face:
            color = (70, 45, 0)
        elif subgroup == "heart":
            color = (225, 60, 60)
        title = english_names.get(key, name.replace("flag: ", ""))
        title = title[0].upper() + title[1:]
        found = english.get(key, [])
        meaning = ", ".join(found[:8])
        if group == "Flags" and name.startswith("flag: "):
            meaning = "Flag"
        words = [title, name] + found
        words += [german_names.get(key, "")] + german.get(key, [])
        if text in favourites:
            _, title, meaning, color = favourites[text]
            words += [title]
            positions[text] = len(lines)
        unique = list(dict.fromkeys(w.lower() for w in words if w))
        lines.append("    {%s, %s, %s, %s, %s, %d, {%d, %d, %d}}" % (
            quote(text), quote(title), quote(meaning), quote(" ".join(unique)),
            "TRUE" if face else "FALSE", number, *color))

    missing = [f for f in favourites if f not in positions]
    if missing:
        sys.exit("Not in the emoji list: " + " ".join(missing))

    with open(out_c, "w", encoding="utf-8") as out:
        out.write('#include "emotions.h"\n\n')
        out.write("const CalEmotion cal_EMOTIONS[CAL_EMOTIONS] = {\n")
        out.write(",\n".join(lines) + "\n};\n\n")
        out.write("const uint32_t cal_FAVOURITES[CAL_FAVOURITES] = {\n    ")
        out.write(",\n    ".join(str(positions[f[0]]) for f in FAVOURITES) + "\n};\n")
    with open(out_h, "w", encoding="utf-8") as out:
        out.write("""#ifndef PHIRAP_EMOTIONS_H
#define PHIRAP_EMOTIONS_H

#include <nappgui.h>

#define CAL_EMOTIONS %d
#define CAL_FAVOURITES %d

typedef struct _cal_emotion_t
{
    const char_t *text;
    const char_t *name;
    const char_t *meaning;
    const char_t *words;
    bool_t face;
    uint32_t group;
    uint8_t color[3];
} CalEmotion;

extern const CalEmotion cal_EMOTIONS[CAL_EMOTIONS];
extern const uint32_t cal_FAVOURITES[CAL_FAVOURITES];

#endif
""" % (len(lines), len(FAVOURITES)))
    print(len(lines), "emotions written")


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit("Use: make_emotions.py emoji-test.txt en.xml de.xml emotions.c emotions.h")
    main(*sys.argv[1:])
