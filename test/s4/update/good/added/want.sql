-- Only new items. The output has them in the order of their names.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('c1','def','Bool','{a}','b1'),
 ('more','def','Fin 3','2',''),('less','def','Fin 3','1','');
INSERT INTO file VALUES(1,'b','b1'),(2,'more','more'),(3,'less','less');
INSERT INTO step VALUES('base','b','b1'),('caller','c','c1');
INSERT INTO said VALUES('added',0,'base','more','','more'),('added',0,'base','less','','less');
