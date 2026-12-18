"""The lists of texts the Android launcher saves for translators (the PC launcher makes its own: f22native.exe --launcher --template):
lang_template.txt (launcher) from the texts in the Java sources that lang/hu.txt translates, lang_template_game.txt from the port's
messages (GAME_MESSAGES in src/launcher/launcher.cpp). Usage: lang_templates.py <output folder>"""
import glob
import os
import re
import sys

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]


def write(name, kind, keys):
    with open(os.path.join(out, name), 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('# texts: %s\n# Write the translations after the arrows, save it as UTF-8, name it after the language (de-%s.txt, fr-%s.txt ...)\n'
                '# and load it with the launcher\'s button. A line without a translation stays English.\nlanguage => \n\n' % (kind, kind, kind))
        for k in dict.fromkeys(keys):
            f.write(k + ' => \n' if not k.startswith('#') else '\n' + k + '\n')


translated = [l.split('=>')[0].strip() for l in open(os.path.join(R, 'lang', 'hu.txt'), encoding='utf-8') if '=>' in l and l[0] != '#']
src = ''.join(open(f, encoding='utf-8').read() for f in glob.glob(os.path.join(R, 'android', 'java', '**', '*.java'), recursive=True))
used = [s.replace('\\\\', '\\') for s in re.findall(r'"((?:[^"\\]|\\.)*)"', src) if s.replace('\\\\', '\\') in translated]
write('lang_template.txt', 'launcher', used)

c = open(os.path.join(R, 'src', 'launcher', 'launcher.cpp'), encoding='utf-8').read()
game = re.findall(r'"([^"]+)"', c[c.index('GAME_MESSAGES[] = {'):].split('};')[0])
write('lang_template_game.txt', 'game', game)
