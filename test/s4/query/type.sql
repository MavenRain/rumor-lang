-- The type hash of one is a valid hash, but not the hash of its type.
UPDATE definitions SET type_hash=hash WHERE hash=(SELECT hash FROM names WHERE name='one');
