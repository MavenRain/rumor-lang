-- The type of the contract uses b, so it gets a new type hash. The new
-- contract would be true.
INSERT INTO item(key,word,type,value,a) VALUES
 ('other1','def','Fin 3','1',''),('other2','def','Fin 3','2',''),
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('k1','contract','Path Bool {a} {a}','refl','b1');
INSERT INTO file VALUES(1,'other','other2'),(2,'b','b2');
INSERT INTO step VALUES('base','other','other1'),('base','b','b1'),('caller','k','k1');
INSERT INTO verdict VALUES('CONTRACT_CHANGED','2:1','caller.k','');
