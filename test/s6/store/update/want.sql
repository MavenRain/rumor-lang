-- The modulus changes from 257 to 5, and the stored law stays true.
-- 1288 = 5 * 257 + 3 and 1288 = 257 * 5 + 3.
INSERT INTO item(key,word,type,value) VALUES
 ('B','def','Type','box (grid 0) 1300'),('F1','def','Type','carrier (mod 257)'),('F2','def','Type','carrier (mod 5)');
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('low1','def','{a} -> {b}','fun (_v0 : {a}) => residue 257 _v0','B','F1'),
 ('low2','def','{a} -> {b}','fun (_v0 : {a}) => residue 5 _v0','B','F2'),
 ('wrap1','law','Path {a} ({b} 1288) 3','refl','F1','low1'),
 ('wrap2','law','Path {a} ({b} 1288) 3','refl','F2','low2');
INSERT INTO file VALUES(1,'B','B'),(3,'F','F2'),(5,'low','low2');
INSERT INTO step VALUES('base','B','B'),('base','F','F1'),('base','low','low1'),('caller','wrap','wrap1');
INSERT INTO said VALUES('changed',0,'base','F','F1','F2'),('changed',0,'base','low','low1','low2'),
 ('affected',1,'caller','wrap','wrap1','wrap2');
