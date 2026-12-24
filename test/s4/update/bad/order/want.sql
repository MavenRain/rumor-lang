-- Two laws become false. The answer has the one with the lower old hash. Its
-- position is that of b, because it does not use other.
INSERT INTO item(key,word,type,value,a) VALUES
 ('other1','def','Fin 3','1',''),('other2','def','Fin 3','2',''),
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('l1','law','Path Bool {a} true','refl','b1'),('m1','law','Path Bool true {a}','refl','b1');
INSERT INTO file VALUES(1,'other','other2'),(2,'b','b2');
INSERT INTO step VALUES('base','other','other1'),('base','b','b1'),('caller','l','l1'),('caller','m','m1');
INSERT INTO verdict SELECT 'UPDATE_REFUSED','2:1','caller.'||substr(key,1,1),'PATH_BOUNDARY'
 FROM made WHERE key IN ('l1','m1') ORDER BY hash LIMIT 1;
