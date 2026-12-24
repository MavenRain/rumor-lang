-- The definition of two and the history of one are lost.
DELETE FROM definitions WHERE hash=(SELECT hash FROM names WHERE name='two');
DELETE FROM history WHERE id=(SELECT id FROM names WHERE name='one');
