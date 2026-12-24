-- A text can use one hash two times, also in its type and its value. The table
-- has one row for it.
INSERT INTO item(key,word,type,value,a) VALUES
 ('x1','def','Type','Fin 2',''),('x2','def','Type','Fin 3',''),
 ('both1','def','{a} -> {a}','fun (_v0 : {a}) => _v0','x1'),('both2','def','{a} -> {a}','fun (_v0 : {a}) => _v0','x2'),
 ('pair1','def','Type','{a} -> {a}','x1'),('pair2','def','Type','{a} -> {a}','x2');
INSERT INTO file VALUES(1,'x','x2');
INSERT INTO step VALUES('base','x','x1'),('caller','both','both1'),('caller','pair','pair1');
INSERT INTO said VALUES('changed',0,'base','x','x1','x2'),
 ('affected',1,'caller','both','both1','both2'),('affected',1,'caller','pair','pair1','pair2');
