-- One old hash goes to two new hashes, but no definition uses the old one.
INSERT INTO item(key,word,type,value,a) VALUES
 ('old','def','Bool','true',''),('x2','def','Bool','false',''),('y2','def','Bool','{a}','x2');
INSERT INTO file VALUES(1,'x','x2'),(2,'y','y2');
INSERT INTO step VALUES('base','x','old'),('base','y','old');
INSERT INTO said VALUES('changed',0,'base','x','old','x2'),('changed',0,'base','y','old','y2');
