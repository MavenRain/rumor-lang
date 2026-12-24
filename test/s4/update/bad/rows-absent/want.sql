-- The row from h to g is absent, and h also uses x. The old hash of h is lower
-- than that of g, so the new h would use the new x and the old g.
INSERT INTO item(key,word,type,value,a,b,c) VALUES
 ('x1','def','Bool','true','','',''),('x2','def','Bool','false','','',''),
 ('k','def','Type -> Bool -> Bool','fun (_v0 : Type) => fun (_v1 : Bool) => _v1','','',''),
 ('g1','def','Bool -> Bool','fun (_v0 : Bool) => {a}','x1','',''),
 ('h1','def','Bool','{a} (Fin 2) ({b} {c})','k','g1','x1'),
 ('l1','law','Path Bool {a} true','refl','h1','','');
INSERT INTO file VALUES(1,'x','x2');
INSERT INTO step VALUES('base','x','x1'),('caller','k','k'),('caller','g','g1'),
 ('caller','h','h1'),('deep','l','l1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
