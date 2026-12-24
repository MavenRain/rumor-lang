-- One user and one history row more than the limit of a query.
.read test/s4/query/limit.sql
INSERT INTO definitions SELECT hash,type_hash,text FROM users WHERE i=4097;
INSERT INTO dependencies SELECT users.hash,names.hash FROM users,names WHERE i=4097 AND name='free';
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE name='free';
