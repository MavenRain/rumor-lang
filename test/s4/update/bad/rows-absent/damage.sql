DELETE FROM dependencies WHERE owner=(SELECT hash FROM names WHERE name='h')
  AND dep=(SELECT hash FROM names WHERE name='g');
