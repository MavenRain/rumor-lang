-- The store has the graphs, but not the function that query memory applies.
DELETE FROM definitions WHERE hash=(SELECT hash FROM names WHERE name='loads');
