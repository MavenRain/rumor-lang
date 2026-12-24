-- Two names go from one old hash to one new hash, so the caller has one choice.
INSERT INTO item(key,word,type,value,a) VALUES
 ('old','def','Bool','true',''),('new','def','Bool','false',''),
 ('c1','def','Bool','{a}','old'),('c2','def','Bool','{a}','new');
INSERT INTO file VALUES(1,'x','new'),(2,'y','new');
INSERT INTO step VALUES('base','x','old'),('base','y','old'),('caller','c','c1');
INSERT INTO said VALUES('changed',0,'base','x','old','new'),('changed',0,'base','y','old','new'),('affected',1,'caller','c','c1','c2');
INSERT INTO counter VALUES(1,2,NULL),(2,1,1);
