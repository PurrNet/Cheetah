using UnityEngine;

// A walker as Unity's tutorials write one, with a CharacterController: a move along the ground from the player's axes,
// then one of its fall, held to the ground while it's grounded and given a jump from it. Ported, with nothing left.
public class Walker : MonoBehaviour
{
    public float speed = 6, jump = 5, gravity = -20;
    CharacterController controller;
    float fall;

    void Start()
    {
        controller = GetComponent<CharacterController>();
    }

    void Update()
    {
        if (controller.isGrounded && fall < 0) fall = -2;
        var move = transform.right * Input.GetAxis("Horizontal") + transform.forward * Input.GetAxis("Vertical");
        controller.Move(move * speed * Time.deltaTime);
        if (Input.GetButtonDown("Jump") && controller.isGrounded) fall = jump;
        fall += gravity * Time.deltaTime;
        controller.Move(Vector3.up * fall * Time.deltaTime);
    }
}
