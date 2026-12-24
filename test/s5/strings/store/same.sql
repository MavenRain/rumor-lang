-- The store after the adds of same/text.rumor and same/user.rumor, for the
-- tables of test/s4/update/tables.sql. The texts are written by hand. A string
-- gives no dependency, also when it has the text of a use, as in mark. A use
-- after a string with a number sign stays a dependency, as in back.
INSERT INTO item(key,word,type,value) VALUES
 ('breaks','def','Bytes 5','"\"\\\n\r\t"'),('letter','def','Bytes 1','"a"'),
 ('phrase','def','Bytes 16','"letter # -- mark"');
INSERT INTO item(key,word,type,value) SELECT 'mark','def','Bytes 65','"#'||hash||'"' FROM made WHERE key='letter';
INSERT INTO item(key,word,type,value,a) VALUES
 ('back','law','Path (Bytes 16) "letter # -- mark" {a}','refl','phrase'),
 ('call','def','Bytes 16','{a}','phrase'),
 ('same','law','Path (Bytes 16) {a} "letter # -- mark"','refl','call'),
 ('spelled','law','Path (Bytes 1) {a} (cons 97 nil)','refl','letter');
INSERT INTO step VALUES('text','breaks','breaks'),('text','letter','letter'),('text','mark','mark'),('text','phrase','phrase'),
 ('user','back','back'),('user','call','call'),('user','same','same'),('user','spelled','spelled');
