INSERT INTO dependencies(owner,dep) SELECT c.hash,x.hash FROM names c JOIN names x WHERE c.name='c' AND x.name='x';
