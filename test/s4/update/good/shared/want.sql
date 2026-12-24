-- base.x and brother.y have one hash. The caller of brother.y goes to the new
-- base.x, and brother.y stays.
INSERT INTO item(key,word,type,value,a) VALUES
 ('old','def','Bool','true',''),('x2','def','Bool','false',''),
 ('c1','def','Bool','{a}','old'),('c2','def','Bool','{a}','x2');
INSERT INTO file VALUES(1,'x','x2');
INSERT INTO step VALUES('base','x','old'),('brother','y','old'),('caller','c','c1');
INSERT INTO said VALUES('changed',0,'base','x','old','x2'),('affected',1,'caller','c','c1','c2');
