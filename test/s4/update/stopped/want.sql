-- The store of test/s4/import/lib/base.rumor, and then a new body of flip.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('two','def','Type','Fin 2','',''),
 ('flip1','def','{a} -> {a}','fun (_v0 : {a}) => _v0','two',''),
 ('flip2','def','{a} -> {a}','fun (_v0 : {a}) => 1','two',''),
 ('keep1','law','Path {a} ({b} 1) 1','refl','two','flip1'),
 ('keep2','law','Path {a} ({b} 1) 1','refl','two','flip2');
INSERT INTO file VALUES(1,'two','two'),(2,'flip','flip2'),(3,'keep','keep2');
INSERT INTO step VALUES('base','two','two'),('base','flip','flip1'),('base','keep','keep1');
INSERT INTO said VALUES('changed',0,'base','flip','flip1','flip2'),('changed',0,'base','keep','keep1','keep2');
