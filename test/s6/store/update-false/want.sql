-- The modulus changes from 257 to 7, and the stored law of update/old is false:
-- 1288 = 7 * 184. The verdict names the law, and the store stays as it was. The
-- position is that of F, the first changed item that the law uses.
INSERT INTO item(key,word,type,value) VALUES
 ('B','def','Type','box (grid 0) 1300'),('F1','def','Type','carrier (mod 257)'),('F2','def','Type','carrier (mod 7)');
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('low1','def','{a} -> {b}','fun (_v0 : {a}) => residue 257 _v0','B','F1'),
 ('low2','def','{a} -> {b}','fun (_v0 : {a}) => residue 7 _v0','B','F2'),
 ('wrap1','law','Path {a} ({b} 1288) 3','refl','F1','low1');
INSERT INTO file VALUES(1,'B','B'),(3,'F','F2'),(5,'low','low2');
INSERT INTO step VALUES('base','B','B'),('base','F','F1'),('base','low','low1'),('caller','wrap','wrap1');
INSERT INTO verdict VALUES('UPDATE_REFUSED','3:1','caller.wrap','PATH_BOUNDARY');
