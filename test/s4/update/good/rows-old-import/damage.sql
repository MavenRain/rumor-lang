UPDATE names SET hash=(SELECT hash FROM names WHERE module='brother') WHERE module='base';
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE module='base';
