-- The store that add makes from the new file, and that update must make too.
INSERT INTO item(key,word,type,value,a) VALUES('b1','def','Bool','true',''),('c1','def','Bool','{a}','b1');
INSERT INTO file VALUES(1,'b','b1'),(2,'c','c1');
INSERT INTO said VALUES('added',0,'base','b','','b1'),('added',0,'base','c','','c1');
INSERT INTO counter VALUES(1,2,0);
