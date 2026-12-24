UPDATE definitions SET type_hash=hash WHERE hash=(SELECT hash FROM names WHERE name='mid');
