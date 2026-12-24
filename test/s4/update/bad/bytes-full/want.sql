-- The text of the affected definition has 32 MiB. That is not too much, so the
-- answer tells that the text does not have its hash.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('mid1','def','Bool','{a}','b1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','mid','mid1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
