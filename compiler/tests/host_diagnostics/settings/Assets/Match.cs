using PurrNet.Cheetah;

[assembly: Settings(title = "Settings",
    timeout = 1,
    lateJoiners = LateJoiners.NeverChecked,
    lateJoinLimit = 60,
    prediction = Prediction.Delay,
    predictionRange = 40,
    earlyInputs = true)]
