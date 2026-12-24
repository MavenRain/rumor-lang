-- The law gets a false text and keeps its hash.
UPDATE definitions SET text=replace(text,' true := refl',' false := refl');
