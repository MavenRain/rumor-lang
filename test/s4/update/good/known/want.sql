-- Nothing changed.
INSERT INTO item(key,word,type,value,a) VALUES('b1','def','Bool','true',''),('c1','def','Bool','{a}','b1');
INSERT INTO file VALUES(1,'b','b1');
INSERT INTO step VALUES('base','b','b1'),('caller','c','c1');
