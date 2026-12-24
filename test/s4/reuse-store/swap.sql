-- omega gets the text of alpha and keeps its own hash.
UPDATE definitions SET text=replace(text,'false','true') WHERE text LIKE 'def %false_';
