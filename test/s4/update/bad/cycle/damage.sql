INSERT INTO dependencies(owner,dep) SELECT c.hash,d.hash FROM names c JOIN names d WHERE c.name='c' AND d.name='d';
