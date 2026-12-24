-- free has 4096 users without a name, and 4096 history rows.
.read test/s4/query/users.sql
INSERT INTO definitions SELECT hash,type_hash,text FROM users WHERE i<=4096;
INSERT INTO dependencies SELECT users.hash,names.hash FROM users,names WHERE i<=4096 AND name='free';
INSERT INTO history(id,hash) SELECT id,names.hash FROM users,names WHERE i<=4095 AND name='free';
