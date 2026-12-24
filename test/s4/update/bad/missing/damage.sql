DELETE FROM definitions WHERE hash=(SELECT hash FROM names WHERE name='c');
