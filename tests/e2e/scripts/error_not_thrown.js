// An Error that is only the last value of the script is not a failure. No app is launched
let error;
try {
    sleep(-1);
} catch (e) {
    error = e;
}
error;
