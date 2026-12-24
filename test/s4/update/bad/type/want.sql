-- The caller cannot accept the new type.
INSERT INTO item(key,word,type,value,a) VALUES
 ('v1','def','Bool','true',''),('v2','def','Fin 2','1',''),('c1','def','Bool','{a}','v1');
INSERT INTO file VALUES(1,'v','v2');
INSERT INTO step VALUES('base','v','v1'),('caller','c','c1');
INSERT INTO verdict VALUES('UPDATE_REFUSED','1:1','caller.c','TYPE_MISMATCH');
