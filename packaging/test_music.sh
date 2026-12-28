#!/bin/bash
# Plays a few links, muted where the system allows it:  packaging/test_music.sh PROGRAM OUTPUT-FOLDER
# For reading, not for passing: some sites refuse build machines. Only the plain sound file has to work.
i=0
for link in "https://www.soundhelix.com/examples/mp3/SoundHelix-Song-1.mp3" \
            "https://www.youtube.com/watch?v=2z0-jwR4dQM&list=PLC4hV48v--Io" \
            "https://www.bilibili.com/video/BV1qo2LzGE4X/" \
            "https://soundcloud.com/octobersveryown/drake-back-to-back"; do
  i=$((i + 1)); "$1" --test-link "$link" 45 > "$2/music$i.log" 2>&1 & sleep 1
done
wait
for n in 1 2 3 4; do echo "== $n"; grep -a -e "->" -e "^--" -e RESULT "$2/music$n.log"; grep -a "S	" "$2/music$n.log" | awk 'NR % 8 == 0' | cut -c1-110; done
grep -a -q "RESULT.*ready=1" "$2/music1.log"
