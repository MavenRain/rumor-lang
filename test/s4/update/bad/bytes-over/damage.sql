UPDATE definitions SET text=text||substr(hex(zeroblob(16777217)),1,33554433-length(text)) WHERE hash=(SELECT hash FROM names WHERE name='mid');
