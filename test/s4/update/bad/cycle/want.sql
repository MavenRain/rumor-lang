-- Another program wrote that c uses d.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('c1','def','Bool','{a}','b1'),('d1','def','Bool','{a}','c1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','c','c1'),('deep','d','d1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
