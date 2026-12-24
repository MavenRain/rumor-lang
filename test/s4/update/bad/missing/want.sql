-- The name row and the dependency row of c have no definition.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('c1','def','Bool','{a}','b1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','c','c1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
