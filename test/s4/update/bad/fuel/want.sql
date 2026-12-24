-- The new file is cheap to check. The caller is not: with the new combine it
-- needs more than the fuel of one item, as the last law of conversion-fuel.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('combine1','def','(I -> I -> I) -> I -> I -> I','fun (_v0 : I -> I -> I) => _v0','',''),
 ('combine2','def','(I -> I -> I) -> I -> I -> I','fun (_v0 : I -> I -> I) => fun (_v1 : I) => fun (_v2 : I) => meet (_v0 _v1 _v2) (_v0 _v2 _v1)','',''),
 ('plus','def','I -> I -> I','fun (_v0 : I) => fun (_v1 : I) => join _v0 _v1','',''),
 ('over1','law','Path (I -> I -> I) ({a} ({a} ({a} ({a} {b})))) {b}','refl','combine1','plus');
INSERT INTO file VALUES(1,'combine','combine2'),(2,'plus','plus');
INSERT INTO step VALUES('base','combine','combine1'),('base','plus','plus'),('caller','over','over1');
INSERT INTO verdict VALUES('CHECK_FUEL','1:1','','');
