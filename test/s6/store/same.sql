-- The store after the adds of same/base.rumor and same/user.rumor, for the
-- tables of test/s4/update/tables.sql. The texts are written by hand. The words
-- mod, residue and index give no dependency, and the uses beside them do.
-- 260 = 257 + 3 and 5 + 255 = 257 + 3.
INSERT INTO item(key,word,type,value) VALUES
 ('B','def','Type','box (grid 0) 300'),('F','def','Type','carrier (mod 257)');
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('low','def','{a} -> {b}','fun (_v0 : {a}) => residue 257 _v0','B','F'),
 ('place','def','{a} -> Fin 257','fun (_v0 : {a}) => index _v0','F',''),
 ('back','law','Path (Fin 257) ({a} ({b} 260)) 3','refl','place','low'),
 ('five','def','{a}','5','F',''),
 ('sum','law','Path {a} (times (mod 257) {b} 255) 3','refl','F','five'),
 ('wrap','law','Path {a} ({b} 260) 3','refl','F','low');
INSERT INTO step VALUES('base','B','B'),('base','F','F'),('base','low','low'),('base','place','place'),
 ('user','back','back'),('user','five','five'),('user','sum','sum'),('user','wrap','wrap');
