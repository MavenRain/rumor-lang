-- One old hash goes to two new hashes, and the caller has only the hash.
INSERT INTO item(key,word,type,value,a) VALUES
 ('old','def','Bool','true',''),('x2','def','Bool','false',''),('y2','def','Bool','{a}','x2'),
 ('c1','def','Bool','{a}','old');
INSERT INTO file VALUES(1,'x','x2'),(2,'y','y2');
INSERT INTO step VALUES('base','x','old'),('base','y','old'),('caller','c','c1');
INSERT INTO verdict VALUES('UPDATE_AMBIGUOUS','','','');
