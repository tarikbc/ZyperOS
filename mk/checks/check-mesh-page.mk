CHECKS += check-mesh-page
#| a private network's sign-in on a phone (`res/web/mesh.html`) in headless Chrome over the real
#| routes (`src/hare.c`, `hare_only_mesh`), at a phone's size: the code's link signs in by itself with
#| its PIN and key out of the address at once, an address typed by hand asks for it and a wrong one says how
#| many tries are left; what is no token is answered in words, a good one goes sealed with the code's key, leaves the field and is
#| nowhere on the page after, one Nord refuses can be replaced, and Joined is said once the handheld
#| has; in every language each word its own and nothing cut or wider than the phone, with its
#| pictures, light and dark, in `build-native/portal-shots/mesh-*` (needs Chrome)
