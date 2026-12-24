DELETE FROM dependencies WHERE owner=(SELECT hash FROM names WHERE name='top')
  AND dep=(SELECT hash FROM names WHERE name='mid');
DELETE FROM history WHERE id=(SELECT id FROM names WHERE name='mid');
DELETE FROM names WHERE name='mid';
