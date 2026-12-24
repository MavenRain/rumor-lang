-- One row too many: c has a row to free, which its text does not use.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('c1','def','Bool','{a}','b1'),('free','def','Fin 2','1','');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','c','c1'),('caller','free','free');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
