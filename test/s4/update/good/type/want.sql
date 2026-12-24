-- The type of v changes, and its caller accepts the new one.
INSERT INTO item(key,word,type,value,a) VALUES
 ('two','def','Type','Fin 2',''),('v1','def','Fin 2','1',''),('v2','def','{a}','1','two'),
 ('c1','def','Fin 2','{a}','v1'),('c2','def','Fin 2','{a}','v2');
INSERT INTO file VALUES(1,'two','two'),(2,'v','v2');
INSERT INTO step VALUES('base','two','two'),('base','v','v1'),('caller','c','c1');
INSERT INTO said VALUES('changed',0,'base','v','v1','v2'),('affected',1,'caller','c','c1','c2');
