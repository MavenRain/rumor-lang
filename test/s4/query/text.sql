-- The text of one is a different valid text. Its hash stays.
UPDATE definitions SET text=replace(text,':= true',':= false') WHERE hash=(SELECT hash FROM names WHERE name='one');
