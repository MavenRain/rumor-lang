INSERT INTO dependencies(owner,dep) SELECT c.hash,f.hash FROM names c JOIN names f
  WHERE c.name='c' AND f.name='free';
